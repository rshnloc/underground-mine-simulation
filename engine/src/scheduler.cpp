#include "scheduler.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace mine {

double ProductionScheduler::rand_uniform() {
    rng_state_ ^= rng_state_ >> 12;
    rng_state_ ^= rng_state_ << 25;
    rng_state_ ^= rng_state_ >> 27;
    uint64_t val = rng_state_ * 0x2545F4914F6CDD1DULL;
    return static_cast<double>(val >> 11) * (1.0 / 9007199254740992.0);
}

int ProductionScheduler::find_equipment_idx(const std::string& id) const {
    for (int i = 0; i < static_cast<int>(equipment_.size()); ++i) {
        if (equipment_[i].id == id) return i;
    }
    return -1;
}

void ProductionScheduler::init_default_fleet(const MineOperations& ops) {
    equipment_.clear();

    auto node_pos = [&](const std::string& nid) -> Vec3 {
        int idx = ops.find_node(nid);
        return idx >= 0 ? ops.nodes()[idx].pos : Vec3{};
    };

    auto add = [&](const std::string& id, const std::string& name, EquipType type,
                   double pwr_kw, double dsl_kw, double cap_t, double spd_ms,
                   double mtbf_h, double mttr_h, const std::string& start_node) {
        Equipment eq;
        eq.id = id;
        eq.name = name;
        eq.type = type;
        eq.status = (type == EquipType::MAIN_FAN || type == EquipType::AUX_FAN ||
                     type == EquipType::CRUSHER || type == EquipType::MILL)
                        ? EquipStatus::OPERATING
                        : EquipStatus::IDLE;
        eq.power_kw = pwr_kw;
        eq.diesel_kw = dsl_kw;
        eq.capacity_t = cap_t;
        eq.speed_ms = spd_ms;
        eq.mtbf_hours = mtbf_h;
        eq.mttr_hours = mttr_h;
        eq.current_node_id = start_node;
        eq.pos = node_pos(start_node);
        equipment_.push_back(std::move(eq));
    };

    add("JUMBO-01", "Twin-Boom Drill Jumbo 1", EquipType::JUMBO, 130.0, 85.0, 0.0, 4.2, 120.0, 1.5, "N_L1_W");
    add("JUMBO-02", "Twin-Boom Drill Jumbo 2", EquipType::JUMBO, 130.0, 85.0, 0.0, 4.2, 120.0, 1.5, "N_L2_C");
    add("LHD-01", "14t Underground LHD Loader 1", EquipType::LHD, 210.0, 210.0, 14.0, 5.2, 95.0, 2.0, "N_L1_W");
    add("LHD-02", "14t Underground LHD Loader 2", EquipType::LHD, 210.0, 210.0, 14.0, 5.2, 95.0, 2.0, "N_L2_C");
    add("TRUCK-01", "45t Articulated Haul Truck 1", EquipType::TRUCK, 390.0, 390.0, 45.0, 8.2, 110.0, 1.8, "N_L1_W");
    add("TRUCK-02", "45t Articulated Haul Truck 2", EquipType::TRUCK, 390.0, 390.0, 45.0, 8.2, 110.0, 1.8, "N_L2_C");
    add("TRUCK-03", "45t Articulated Haul Truck 3", EquipType::TRUCK, 390.0, 390.0, 45.0, 8.2, 110.0, 1.8, "N_PORTAL");
    add("FAN-MAIN-01", "Surface Main Exhaust Fan", EquipType::MAIN_FAN, 165.0, 0.0, 0.0, 0.0, 300.0, 2.0, "N_EXH_TOP");
    add("FAN-AUX-01", "Level 1 Auxiliary Booster Fan", EquipType::AUX_FAN, 45.0, 0.0, 0.0, 0.0, 180.0, 1.0, "N_L1_W");
    add("FAN-AUX-02", "Level 2/3 Auxiliary Booster Fan", EquipType::AUX_FAN, 45.0, 0.0, 0.0, 0.0, 180.0, 1.0, "N_L2_C");
    add("CRUSHER-01", "Surface Primary Jaw Crusher", EquipType::CRUSHER, 220.0, 0.0, 125.0, 0.0, 220.0, 2.0, "N_CRUSHER");
    add("SAG-MILL-01", "SAG + Ball Mill Grinding Circuit", EquipType::MILL, 1150.0, 0.0, 105.0, 0.0, 250.0, 2.5, "N_CRUSHER");

    schedule_dirty_ = true;
    replan_count_ = 0;
    last_replan_reason_ = "Initial mine schedule";
    prev_vent_ok_.clear();
}

void ProductionScheduler::assign_route(Equipment& eq, int target_node_idx, const MineOperations& ops) {
    if (target_node_idx < 0) return;
    int start_idx = ops.find_node(eq.current_node_id);
    if (start_idx < 0) start_idx = ops.find_node("N_PORTAL");
    auto path = ops.shortest_vehicle_path(start_idx, target_node_idx);
    if (path.size() >= 2) {
        eq.route_nodes = std::move(path);
        eq.route_seg_idx = 0;
        eq.route_seg_t = 0.0;
        eq.target_node_id = ops.nodes()[target_node_idx].id;
        eq.status = EquipStatus::TRAVELLING;
    } else if (path.size() == 1) {
        eq.route_nodes.clear();
        eq.current_node_id = ops.nodes()[target_node_idx].id;
        eq.target_node_id = eq.current_node_id;
        eq.pos = ops.nodes()[target_node_idx].pos;
    }
}

void ProductionScheduler::move_equipment_along_route(Equipment& eq, double dt_s, const MineOperations& ops) {
    if (eq.route_nodes.size() < 2 || eq.route_seg_idx + 1 >= eq.route_nodes.size()) {
        eq.route_nodes.clear();
        return;
    }

    double remaining_dt = dt_s;
    while (remaining_dt > 1e-6 && eq.route_seg_idx + 1 < eq.route_nodes.size()) {
        int a = eq.route_nodes[eq.route_seg_idx];
        int b = eq.route_nodes[eq.route_seg_idx + 1];
        Vec3 pa = ops.nodes()[a].pos;
        Vec3 pb = ops.nodes()[b].pos;
        Vec3 delta = pb - pa;
        double seg_len = std::max(0.5, delta.norm());

        // Uphill loaded trucks drive slower than empty downhill
        double slope = (pb.y - pa.y) / seg_len;
        double speed_factor = 1.0;
        if (eq.carrying_tonnes > 1.0 && slope > 0.04) speed_factor = 0.65;
        else if (slope < -0.04) speed_factor = 1.08;

        double spd = std::max(1.0, eq.speed_ms * speed_factor);
        double dt_needed = ((1.0 - eq.route_seg_t) * seg_len) / spd;
        if (remaining_dt >= dt_needed) {
            remaining_dt -= dt_needed;
            eq.route_seg_idx++;
            eq.route_seg_t = 0.0;
            eq.current_node_id = ops.nodes()[b].id;
            eq.pos = pb;
            eq.heading_rad = std::atan2(delta.x, delta.z);
        } else {
            eq.route_seg_t += (remaining_dt * spd) / seg_len;
            eq.pos = pa + delta * eq.route_seg_t;
            eq.heading_rad = std::atan2(delta.x, delta.z);
            remaining_dt = 0.0;
        }
    }

    if (eq.route_seg_idx + 1 >= eq.route_nodes.size()) {
        eq.route_nodes.clear();
        eq.route_seg_idx = 0;
        eq.route_seg_t = 0.0;
        eq.status = EquipStatus::IDLE;
    }
}

void ProductionScheduler::replan(double sim_time_s, MineOperations& ops,
                                 std::vector<ScheduleEvent>& events,
                                 const std::string& reason, bool record_event) {
    schedule_dirty_ = false;
    last_replan_check_s_ = sim_time_s;
    if (record_event) {
        replan_count_++;
        last_replan_reason_ = reason;
    }

    auto& edges = ops.edges();

    // 1. Score all ready headings
    struct Candidate {
        int ei;
        double score;
        bool needs_muck;
        bool needs_drill;
    };
    std::vector<Candidate> cands;
    for (int ei = 0; ei < static_cast<int>(edges.size()); ++ei) {
        if (!ops.is_heading_ready_for_work(ei)) continue;
        const auto& e = edges[ei];
        bool needs_muck = (e.muck_tonnes > 0.5);
        bool needs_drill = (e.muck_tonnes <= 0.5 &&
                            e.cycle_phase != CyclePhase::VENT_CLEAR &&
                            e.cycle_phase != CyclePhase::COMPLETED &&
                            (e.progress < 0.999 || e.stope_rings_remaining > 0));
        if (!needs_muck && !needs_drill && e.cycle_phase != CyclePhase::VENT_CLEAR) continue;

        double score = 10.0;
        if (e.priority_boost) score += 80.0;
        if (e.is_ore_heading) score += 35.0;
        if (e.id == "E_DEC_5" || e.id == "E_DEC_6") score += 28.0; // Unlock Level 3
        if (needs_muck) score += 22.0;
        if (!e.vent_ok) score -= 50.0;
        cands.push_back({ei, score, needs_muck, needs_drill});
    }

    std::sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) {
        return a.score > b.score;
    });

    // Clear old assignments for non-travelling/non-failed units so fleet rebalances cleanly
    for (auto& eq : equipment_) {
        if (eq.status == EquipStatus::FAILED || eq.status == EquipStatus::MAINTENANCE) {
            eq.assigned_edge_id.clear();
            continue;
        }
        if (eq.type == EquipType::JUMBO || eq.type == EquipType::LHD) {
            // Keep assignment only if heading is still valid and vent_ok
            if (!eq.assigned_edge_id.empty()) {
                int ei = ops.find_edge(eq.assigned_edge_id);
                if (ei < 0 || !edges[ei].vent_ok) {
                    eq.assigned_edge_id.clear();
                    if (eq.status != EquipStatus::TRAVELLING) eq.status = EquipStatus::IDLE;
                }
            }
        }
    }

    auto edge_has_equip = [&](const std::string& eid, EquipType t) -> bool {
        for (const auto& eq : equipment_) {
            if (eq.type == t && eq.status != EquipStatus::FAILED &&
                eq.status != EquipStatus::MAINTENANCE && eq.assigned_edge_id == eid) {
                return true;
            }
        }
        return false;
    };

    // 2. Assign healthy Jumbos to top-scoring drill headings with vent_ok
    for (auto& eq : equipment_) {
        if (eq.type != EquipType::JUMBO) continue;
        if (eq.status == EquipStatus::FAILED || eq.status == EquipStatus::MAINTENANCE) continue;
        if (!eq.assigned_edge_id.empty()) {
            int ei = ops.find_edge(eq.assigned_edge_id);
            if (ei >= 0 && edges[ei].vent_ok && edges[ei].muck_tonnes <= 0.5 &&
                edges[ei].cycle_phase != CyclePhase::VENT_CLEAR &&
                (edges[ei].progress < 0.999 || edges[ei].stope_rings_remaining > 0)) {
                continue;
            }
            eq.assigned_edge_id.clear();
        }
        for (const auto& c : cands) {
            const auto& e = edges[c.ei];
            if (!c.needs_drill || !e.vent_ok) continue;
            if (edge_has_equip(e.id, EquipType::JUMBO)) continue;
            eq.assigned_edge_id = e.id;
            int target_node = ops.nearest_loading_node_for_edge(c.ei);
            if (eq.current_node_id != ops.nodes()[target_node].id) {
                assign_route(eq, target_node, ops);
            } else {
                eq.status = EquipStatus::OPERATING;
            }
            break;
        }
        if (eq.assigned_edge_id.empty() && eq.status != EquipStatus::TRAVELLING) {
            eq.status = EquipStatus::IDLE;
        }
    }

    // 3. Assign healthy LHDs to top-scoring muckpile headings with vent_ok
    for (auto& eq : equipment_) {
        if (eq.type != EquipType::LHD) continue;
        if (eq.status == EquipStatus::FAILED || eq.status == EquipStatus::MAINTENANCE) continue;
        if (!eq.assigned_edge_id.empty()) {
            int ei = ops.find_edge(eq.assigned_edge_id);
            if (ei >= 0 && edges[ei].vent_ok && edges[ei].muck_tonnes > 0.5) continue;
            eq.assigned_edge_id.clear();
        }
        for (const auto& c : cands) {
            const auto& e = edges[c.ei];
            if (!c.needs_muck || !e.vent_ok) continue;
            if (edge_has_equip(e.id, EquipType::LHD)) continue;
            eq.assigned_edge_id = e.id;
            int target_node = ops.nearest_loading_node_for_edge(c.ei);
            if (eq.current_node_id != ops.nodes()[target_node].id) {
                assign_route(eq, target_node, ops);
            } else {
                eq.status = EquipStatus::OPERATING;
            }
            break;
        }
        if (eq.assigned_edge_id.empty() && eq.status != EquipStatus::TRAVELLING) {
            eq.status = EquipStatus::IDLE;
        }
    }

    // 4. Assign Trucks to active muckpiles or surface dump if already loaded
    int crusher_idx = ops.find_node("N_CRUSHER");
    int waste_idx = ops.find_node("N_WASTE");
    std::vector<int> muck_edges;
    for (const auto& c : cands) {
        if (c.needs_muck && edges[c.ei].vent_ok) muck_edges.push_back(c.ei);
    }

    int muck_rr = 0;
    for (auto& eq : equipment_) {
        if (eq.type != EquipType::TRUCK) continue;
        if (eq.status == EquipStatus::FAILED || eq.status == EquipStatus::MAINTENANCE) continue;
        if (eq.carrying_tonnes > 1.0) {
            int dest = eq.carrying_is_ore ? crusher_idx : waste_idx;
            if (eq.route_nodes.empty() && eq.current_node_id != ops.nodes()[dest].id) {
                assign_route(eq, dest, ops);
            }
            continue;
        }
        if (!muck_edges.empty()) {
            // Re-target idle trucks or trucks whose old target became blocked
            int cur_ei = ops.find_edge(eq.assigned_edge_id);
            bool cur_ok = (cur_ei >= 0 && edges[cur_ei].vent_ok && edges[cur_ei].muck_tonnes > 0.5);
            if (!cur_ok) {
                int chosen_ei = muck_edges[muck_rr % muck_edges.size()];
                muck_rr++;
                eq.assigned_edge_id = edges[chosen_ei].id;
                int load_node = ops.nearest_loading_node_for_edge(chosen_ei);
                if (eq.current_node_id != ops.nodes()[load_node].id) {
                    assign_route(eq, load_node, ops);
                } else {
                    eq.status = EquipStatus::OPERATING;
                }
            }
        } else {
            eq.assigned_edge_id.clear();
            if (eq.status != EquipStatus::TRAVELLING) eq.status = EquipStatus::IDLE;
        }
    }

    // 5. Rebuild dynamic ScheduleTask list and recalculate shift forecast
    tasks_.clear();
    int active_jumbos = 0, active_lhds = 0, active_trucks = 0;
    for (const auto& eq : equipment_) {
        if (eq.status == EquipStatus::FAILED || eq.status == EquipStatus::MAINTENANCE) continue;
        if (eq.type == EquipType::JUMBO) active_jumbos++;
        if (eq.type == EquipType::LHD) active_lhds++;
        if (eq.type == EquipType::TRUCK) active_trucks++;
    }

    auto find_assigned_name = [&](const std::string& eid, EquipType t) -> std::string {
        for (const auto& eq : equipment_) {
            if (eq.type == t && eq.assigned_edge_id == eid &&
                eq.status != EquipStatus::FAILED && eq.status != EquipStatus::MAINTENANCE) {
                return eq.id;
            }
        }
        return "UNASSIGNED";
    };

    int prio = 1;
    int vent_hold_count = 0;
    int post_blast_clear_count = 0;
    for (const auto& c : cands) {
        const auto& e = edges[c.ei];
        ScheduleTask task;
        task.task_id = "TSK-" + std::to_string(prio);
        task.edge_id = e.id;
        task.edge_name = e.name;
        task.priority = prio++;

        if (c.needs_muck) {
            task.operation = "MUCK_AND_HAUL";
            task.target_tonnes = e.muck_tonnes;
            task.assigned_equip_id = find_assigned_name(e.id, EquipType::LHD);
            task.est_duration_min = std::max(5.0, e.muck_tonnes / 4.5);
        } else if (e.cycle_phase == CyclePhase::VENT_CLEAR) {
            task.operation = "VENT_CLEARANCE";
            task.target_tonnes = 0.0;
            task.assigned_equip_id = e.aux_fan_id.empty() ? "FAN-MAIN-01" : e.aux_fan_id;
            task.est_duration_min = 6.0;
        } else {
            task.operation = e.is_ore_heading && e.progress >= 0.999 ? "STOPE_RING_DRILL_BLAST" : "DEV_DRILL_BLAST";
            task.target_tonnes = e.is_ore_heading ? 220.0 : 140.0;
            task.assigned_equip_id = find_assigned_name(e.id, EquipType::JUMBO);
            task.est_duration_min = 18.0;
        }

        if (!e.vent_ok) {
            task.status = "VENT_HOLD";
            if (e.cycle_phase == CyclePhase::VENT_CLEAR && e.velocity_ms >= 0.45) {
                post_blast_clear_count++;
            } else {
                vent_hold_count++;
            }
        } else if (task.assigned_equip_id == "UNASSIGNED") {
            task.status = "DELAYED";
        } else {
            task.status = "ACTIVE";
        }
        task.remaining_min = task.est_duration_min * (1.0 - e.cycle_progress);
        tasks_.push_back(std::move(task));
    }

    // Forecast shift tonnage from active fleet bottlenecks & unblocked headings
    double truck_cap_shift = active_trucks * 480.0;
    double lhd_cap_shift = active_lhds * 680.0;
    double jumbo_cap_shift = active_jumbos * 660.0;
    double vent_factor = cands.empty()
        ? 0.0
        : std::max(0.25, 1.0 - 0.16 * vent_hold_count - 0.03 * post_blast_clear_count);
    forecast_shift_tonnes_ = std::min({shift_target_tonnes_ * 1.15, truck_cap_shift, lhd_cap_shift, jumbo_cap_shift}) * vent_factor;

    if (record_event) {
        ScheduleEvent ev;
        ev.sim_time_s = sim_time_s;
        ev.severity = (active_trucks < 2 || active_lhds < 1 || vent_hold_count > 0) ? "WARN" : "INFO";
        ev.category = "SCHEDULE";
        ev.message = "Schedule re-planned (" + reason + "): active trucks=" + std::to_string(active_trucks) +
                     ", LHDs=" + std::to_string(active_lhds) + ", forecast=" +
                     std::to_string(static_cast<int>(std::round(forecast_shift_tonnes_))) + " t/shift";
        events.push_back(std::move(ev));
    }
}

bool ProductionScheduler::trigger_failure(const std::string& equip_id, double sim_time_s,
                                          MineOperations& ops, std::vector<ScheduleEvent>& events,
                                          const std::string& reason) {
    int idx = find_equipment_idx(equip_id);
    if (idx < 0) return false;
    auto& eq = equipment_[idx];
    if (eq.status == EquipStatus::FAILED) return true;

    eq.status = EquipStatus::FAILED;
    eq.health = std::min(eq.health, 28.0);
    eq.repair_remaining_s = eq.mttr_hours * 900.0; // Accelerated sim repair timer (~22-35 min sim time)
    std::string old_edge = eq.assigned_edge_id;
    eq.assigned_edge_id.clear();

    ScheduleEvent ev;
    ev.sim_time_s = sim_time_s;
    ev.severity = "CRITICAL";
    ev.category = "EQUIPMENT";
    ev.message = eq.id + " FAILED (" + reason + ")" +
                 (old_edge.empty() ? "" : " while assigned to " + old_edge) +
                 " — triggering automatic schedule re-plan";
    events.push_back(std::move(ev));

    replan(sim_time_s, ops, events, eq.id + " breakdown", true);
    return true;
}

bool ProductionScheduler::repair_equipment(const std::string& equip_id, double sim_time_s,
                                           MineOperations& ops, std::vector<ScheduleEvent>& events) {
    int idx = find_equipment_idx(equip_id);
    if (idx < 0) return false;
    auto& eq = equipment_[idx];

    eq.health = 100.0;
    eq.repair_remaining_s = 0.0;
    eq.status = (eq.type == EquipType::MAIN_FAN || eq.type == EquipType::AUX_FAN ||
                 eq.type == EquipType::CRUSHER || eq.type == EquipType::MILL)
                    ? EquipStatus::OPERATING
                    : EquipStatus::IDLE;

    ScheduleEvent ev;
    ev.sim_time_s = sim_time_s;
    ev.severity = "INFO";
    ev.category = "EQUIPMENT";
    ev.message = eq.id + " repaired and returned to service — updating production schedule";
    events.push_back(std::move(ev));

    replan(sim_time_s, ops, events, eq.id + " restored", true);
    return true;
}

bool ProductionScheduler::set_fan_rpm(const std::string& equip_id, double rpm_ratio, double sim_time_s,
                                      MineOperations& ops, std::vector<ScheduleEvent>& events) {
    (void)ops;
    int idx = find_equipment_idx(equip_id);
    if (idx < 0) return false;
    auto& eq = equipment_[idx];
    if (eq.type != EquipType::MAIN_FAN && eq.type != EquipType::AUX_FAN) return false;
    eq.rpm_ratio = std::clamp(rpm_ratio, 0.0, 1.35);

    ScheduleEvent ev;
    ev.sim_time_s = sim_time_s;
    ev.severity = "INFO";
    ev.category = "VENTILATION";
    ev.message = eq.id + " speed adjusted to " + std::to_string(static_cast<int>(std::round(eq.rpm_ratio * 100.0))) + "% RPM";
    events.push_back(std::move(ev));
    return true;
}

void ProductionScheduler::step(double dt_s, double sim_time_s, MineOperations& ops,
                               GeologyModel& geology, PlantState& plant,
                               std::vector<ScheduleEvent>& events) {
    auto& edges = ops.edges();
    int crusher_idx = ops.find_node("N_CRUSHER");
    int waste_idx = ops.find_node("N_WASTE");

    // Detect ventilation status transitions on active headings
    bool vent_changed = false;
    for (auto& e : edges) {
        if (e.is_surface) continue;
        auto it = prev_vent_ok_.find(e.id);
        if (it == prev_vent_ok_.end()) {
            prev_vent_ok_[e.id] = e.vent_ok;
        } else if (it->second != e.vent_ok) {
            it->second = e.vent_ok;
            vent_changed = true;
            ScheduleEvent ev;
            ev.sim_time_s = sim_time_s;
            ev.severity = e.vent_ok ? "INFO" : "WARN";
            ev.category = "VENTILATION";
            ev.message = e.vent_ok
                ? ("Ventilation limits restored at " + e.id + " — heading cleared for work")
                : ("Ventilation hold at " + e.id + ": " + e.vent_hold_reason);
            events.push_back(std::move(ev));
        }

        // Auto-release VENT_CLEAR when gases & airflow meet safety limits
        if (e.cycle_phase == CyclePhase::VENT_CLEAR && e.vent_ok) {
            e.cycle_phase = (e.muck_tonnes > 0.5) ? CyclePhase::MUCKING : CyclePhase::INACTIVE;
            e.cycle_progress = 0.0;
            schedule_dirty_ = true;
        }
    }

    if (vent_changed) {
        replan(sim_time_s, ops, events, "Ventilation interlock update", true);
    }

    // 1. Equipment health, repair countdown, and optional stochastic faults
    for (auto& eq : equipment_) {
        if (eq.status == EquipStatus::FAILED || eq.status == EquipStatus::MAINTENANCE) {
            if (eq.repair_remaining_s > 0.0) {
                eq.repair_remaining_s -= dt_s;
                if (eq.repair_remaining_s <= 0.0) {
                    repair_equipment(eq.id, sim_time_s, ops, events);
                }
            }
            continue;
        }
        if (eq.status == EquipStatus::OPERATING || eq.status == EquipStatus::TRAVELLING) {
            eq.operating_hours += dt_s / 3600.0;
            eq.health = std::max(35.0, eq.health - 0.0025 * (dt_s / 60.0));
            if (auto_faults_enabled_) {
                double p_fail = (dt_s / 3600.0) / std::max(10.0, eq.mtbf_hours);
                if (rand_uniform() < p_fail) {
                    trigger_failure(eq.id, sim_time_s, ops, events, "Wear-out / MTBF stochastic trip");
                }
            }
        }
    }

    // 2. Step Jumbos (Drilling -> Charging -> Blasting)
    for (auto& eq : equipment_) {
        if (eq.type != EquipType::JUMBO) continue;
        if (eq.status == EquipStatus::FAILED || eq.status == EquipStatus::MAINTENANCE) continue;
        if (eq.status == EquipStatus::TRAVELLING) {
            move_equipment_along_route(eq, dt_s, ops);
            continue;
        }
        if (eq.assigned_edge_id.empty()) {
            eq.status = EquipStatus::IDLE;
            schedule_dirty_ = true;
            continue;
        }
        int ei = ops.find_edge(eq.assigned_edge_id);
        if (ei < 0 || !edges[ei].vent_ok) {
            eq.status = EquipStatus::VENT_HOLD;
            schedule_dirty_ = true;
            continue;
        }
        auto& e = edges[ei];
        if (e.muck_tonnes > 0.5 || e.cycle_phase == CyclePhase::VENT_CLEAR ||
            (e.progress >= 0.999 && e.stope_rings_remaining <= 0)) {
            eq.assigned_edge_id.clear();
            eq.status = EquipStatus::IDLE;
            schedule_dirty_ = true;
            continue;
        }

        eq.status = EquipStatus::OPERATING;
        // Place jumbo near face
        Vec3 face = ops.nodes()[e.from_idx].pos + (ops.nodes()[e.to_idx].pos - ops.nodes()[e.from_idx].pos) * std::max(0.05, e.progress);
        eq.pos = face;

        if (e.cycle_phase == CyclePhase::INACTIVE) {
            e.cycle_phase = CyclePhase::DRILLING;
            e.cycle_progress = 0.0;
        }
        if (e.cycle_phase == CyclePhase::DRILLING) {
            // Very hard rock or very fractured rock slows drilling slightly
            double rmr_factor = (e.avg_rmr < 45.0) ? 0.78 : (e.avg_rmr > 75.0 ? 0.88 : 1.0);
            e.cycle_progress += (dt_s / 55.0) * rmr_factor;
            if (e.cycle_progress >= 1.0) {
                e.cycle_phase = CyclePhase::CHARGING;
                e.cycle_progress = 0.0;
            }
        } else if (e.cycle_phase == CyclePhase::CHARGING) {
            e.cycle_progress += dt_s / 20.0;
            if (e.cycle_progress >= 1.0) {
                e.cycle_phase = CyclePhase::BLASTING;
                e.cycle_progress = 1.0;
                ops.execute_blast(ei, geology, events, sim_time_s);
                eq.assigned_edge_id.clear();
                eq.status = EquipStatus::IDLE;
                schedule_dirty_ = true;
            }
        }
    }

    // 3. Step LHDs (Mucking broken rock to loading bays)
    for (auto& eq : equipment_) {
        if (eq.type != EquipType::LHD) continue;
        if (eq.status == EquipStatus::FAILED || eq.status == EquipStatus::MAINTENANCE) continue;
        if (eq.status == EquipStatus::TRAVELLING) {
            move_equipment_along_route(eq, dt_s, ops);
            continue;
        }
        if (eq.assigned_edge_id.empty()) {
            eq.status = EquipStatus::IDLE;
            schedule_dirty_ = true;
            continue;
        }
        int ei = ops.find_edge(eq.assigned_edge_id);
        if (ei < 0 || !edges[ei].vent_ok) {
            eq.status = EquipStatus::VENT_HOLD;
            schedule_dirty_ = true;
            continue;
        }
        auto& e = edges[ei];
        if (e.muck_tonnes <= 0.1) {
            e.muck_tonnes = 0.0;
            e.cycle_phase = (e.progress >= 0.999 && e.stope_rings_remaining <= 0)
                                ? CyclePhase::COMPLETED
                                : CyclePhase::INACTIVE;
            e.cycle_progress = 0.0;
            eq.assigned_edge_id.clear();
            eq.status = EquipStatus::IDLE;
            schedule_dirty_ = true;
            continue;
        }

        eq.status = EquipStatus::OPERATING;
        e.cycle_phase = CyclePhase::MUCKING;
        // Oscillate LHD visually between heading face and loading junction
        double osc = 0.5 * (1.0 + std::sin(sim_time_s * 0.25));
        Vec3 pa = ops.nodes()[e.from_idx].pos;
        Vec3 pb = pa + (ops.nodes()[e.to_idx].pos - pa) * std::max(0.1, e.progress);
        eq.pos = pa + (pb - pa) * osc;
        eq.heading_rad = std::atan2(pb.x - pa.x, pb.z - pa.z);

        // LHD continuously loads/stages muckpile towards waiting trucks, or cleans remnants
        e.cycle_progress = std::clamp(1.0 - (e.muck_tonnes / 220.0), 0.0, 0.99);
    }

    // 4. Step Haul Trucks (3D underground routing, loading muck, dumping to Crusher ROM or Waste Dump)
    for (auto& eq : equipment_) {
        if (eq.type != EquipType::TRUCK) continue;
        if (eq.status == EquipStatus::FAILED || eq.status == EquipStatus::MAINTENANCE) continue;

        if (!eq.route_nodes.empty()) {
            eq.status = EquipStatus::TRAVELLING;
            move_equipment_along_route(eq, dt_s, ops);
            if (!eq.route_nodes.empty()) continue;
        }

        // Arrived at destination!
        if (eq.carrying_tonnes > 0.5) {
            if (eq.carrying_is_ore) {
                double old_t = plant.rom_stockpile_t;
                double new_t = old_t + eq.carrying_tonnes;
                plant.rom_cu_pct = (old_t * plant.rom_cu_pct + eq.carrying_tonnes * eq.carrying_cu_pct) / new_t;
                plant.rom_au_gpt = (old_t * plant.rom_au_gpt + eq.carrying_tonnes * eq.carrying_au_gpt) / new_t;
                plant.rom_bwi = (old_t * plant.rom_bwi + eq.carrying_tonnes * eq.carrying_bwi) / new_t;
                plant.rom_p80_mm = (old_t * plant.rom_p80_mm + eq.carrying_tonnes * eq.carrying_p80_mm) / new_t;
                plant.rom_stockpile_t = new_t;
            } else {
                plant.waste_dump_t += eq.carrying_tonnes;
            }
            eq.trips_completed++;
            eq.tonnes_moved += eq.carrying_tonnes;
            eq.carrying_tonnes = 0.0;
            schedule_dirty_ = true;
            continue;
        }

        // Empty truck at loading bay -> check assigned muckpile
        int ei = ops.find_edge(eq.assigned_edge_id);
        if (ei >= 0 && edges[ei].vent_ok && edges[ei].muck_tonnes > 0.5) {
            // Require at least one healthy LHD operating in the mine (or at the heading) to load trucks
            bool has_lhd = false;
            for (const auto& lhd : equipment_) {
                if (lhd.type == EquipType::LHD &&
                    lhd.status != EquipStatus::FAILED && lhd.status != EquipStatus::MAINTENANCE) {
                    has_lhd = true;
                    break;
                }
            }
            if (has_lhd) {
                auto& e = edges[ei];
                double take = std::min(eq.capacity_t, e.muck_tonnes);
                e.muck_tonnes -= take;
                eq.carrying_tonnes = take;
                eq.carrying_cu_pct = e.muck_cu_pct;
                eq.carrying_au_gpt = e.muck_au_gpt;
                eq.carrying_bwi = e.muck_bwi;
                eq.carrying_p80_mm = e.muck_p80_mm;
                eq.carrying_is_ore = e.muck_is_ore;

                if (e.muck_tonnes <= 0.1) {
                    e.muck_tonnes = 0.0;
                    e.cycle_phase = (e.progress >= 0.999 && e.stope_rings_remaining <= 0)
                                        ? CyclePhase::COMPLETED
                                        : CyclePhase::INACTIVE;
                    e.cycle_progress = 0.0;
                }

                int dest = eq.carrying_is_ore ? crusher_idx : waste_idx;
                assign_route(eq, dest, ops);
                schedule_dirty_ = true;
            } else {
                eq.status = EquipStatus::IDLE;
            }
        } else {
            eq.status = EquipStatus::IDLE;
            schedule_dirty_ = true;
        }
    }

    if (schedule_dirty_ || (sim_time_s - last_replan_check_s_) >= 15.0) {
        replan(sim_time_s, ops, events, "Dynamic fleet & heading synchronization", false);
    }
}

JsonValue ProductionScheduler::fleet_json() const {
    JsonValue arr = JsonValue::array();
    for (const auto& eq : equipment_) {
        JsonValue j = JsonValue::object();
        j["id"] = eq.id;
        j["name"] = eq.name;
        j["type"] = equip_type_str(eq.type);
        j["status"] = equip_status_str(eq.status);
        j["health"] = eq.health;
        j["operating_hours"] = eq.operating_hours;
        j["mtbf_hours"] = eq.mtbf_hours;
        j["mttr_hours"] = eq.mttr_hours;
        j["repair_remaining_s"] = eq.repair_remaining_s;
        j["power_kw"] = eq.power_kw;
        j["diesel_kw"] = eq.diesel_kw;
        j["capacity_t"] = eq.capacity_t;
        j["rpm_ratio"] = eq.rpm_ratio;
        j["assigned_edge_id"] = eq.assigned_edge_id;
        j["current_node_id"] = eq.current_node_id;
        j["target_node_id"] = eq.target_node_id;
        j["x"] = eq.pos.x;
        j["y"] = eq.pos.y;
        j["z"] = eq.pos.z;
        j["heading_rad"] = eq.heading_rad;
        j["carrying_tonnes"] = eq.carrying_tonnes;
        j["carrying_cu_pct"] = eq.carrying_cu_pct;
        j["carrying_is_ore"] = eq.carrying_is_ore;
        j["trips_completed"] = eq.trips_completed;
        j["tonnes_moved"] = eq.tonnes_moved;
        arr.push_back(std::move(j));
    }
    return arr;
}

JsonValue ProductionScheduler::schedule_json() const {
    JsonValue j = JsonValue::object();
    j["replan_count"] = replan_count_;
    j["last_replan_reason"] = last_replan_reason_;
    j["shift_target_tonnes"] = shift_target_tonnes_;
    j["forecast_shift_tonnes"] = forecast_shift_tonnes_;
    j["auto_faults_enabled"] = auto_faults_enabled_;

    JsonValue jtasks = JsonValue::array();
    for (const auto& t : tasks_) {
        JsonValue item = JsonValue::object();
        item["task_id"] = t.task_id;
        item["edge_id"] = t.edge_id;
        item["edge_name"] = t.edge_name;
        item["operation"] = t.operation;
        item["assigned_equip_id"] = t.assigned_equip_id;
        item["priority"] = t.priority;
        item["status"] = t.status;
        item["est_duration_min"] = t.est_duration_min;
        item["remaining_min"] = t.remaining_min;
        item["target_tonnes"] = t.target_tonnes;
        jtasks.push_back(std::move(item));
    }
    j["tasks"] = std::move(jtasks);
    return j;
}

} // namespace mine
