#include "mining.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <queue>
#include <sstream>
#include <unordered_map>

namespace mine {

std::string MineOperations::support_from_rmr(double rmr) {
    if (rmr >= 70.0) return "Spot Rockbolts (2.4m)";
    if (rmr >= 55.0) return "Pattern Bolts (1.5m) + Mesh";
    if (rmr >= 40.0) return "Pattern Bolts (1.2m) + Mesh + 50mm Shotcrete";
    return "Heavy Shotcrete (100mm) + Steel Sets";
}

bool MineOperations::load_layout_json(const std::string& path, GeologyModel& geology) {
    std::ifstream in(path);
    if (!in.is_open()) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    JsonValue root = JsonValue::parse(ss.str());

    nodes_.clear();
    edges_.clear();

    std::unordered_map<std::string, int> node_map;
    for (const auto& jn : root.get("nodes").as_array()) {
        MineNode n;
        n.id = jn.get("id").as_string();
        n.name = jn.get("name").as_string();
        n.pos = {jn.get("x").as_double(), jn.get("y").as_double(), jn.get("z").as_double()};
        n.type = jn.get("type").as_string();
        n.is_surface = jn.get("is_surface").as_bool(false);
        node_map[n.id] = static_cast<int>(nodes_.size());
        nodes_.push_back(std::move(n));
    }

    for (const auto& je : root.get("edges").as_array()) {
        MineEdge e;
        e.id = je.get("id").as_string();
        e.name = je.get("name").as_string();
        e.from_id = je.get("from").as_string();
        e.to_id = je.get("to").as_string();
        e.from_idx = node_map.count(e.from_id) ? node_map[e.from_id] : -1;
        e.to_idx = node_map.count(e.to_id) ? node_map[e.to_id] : -1;
        e.width = je.get("width").as_double(5.2);
        e.height = je.get("height").as_double(5.0);
        e.friction_k = je.get("friction_k").as_double(0.012);
        e.regulator_r = je.get("regulator_r").as_double(0.0);
        e.progress = std::clamp(je.get("progress").as_double(0.0), 0.0, 1.0);
        e.is_ore_heading = je.get("is_ore_heading").as_bool(false);
        e.is_vent_raise = je.get("is_vent_raise").as_bool(false);
        e.is_surface = je.get("is_surface").as_bool(false);
        e.aux_fan_id = je.get("aux_fan_id").as_string();

        if (e.from_idx >= 0 && e.to_idx >= 0) {
            e.length = std::max(2.0, (nodes_[e.to_idx].pos - nodes_[e.from_idx].pos).norm());
            e.area = e.width * e.height;
            e.perimeter = 2.0 * (e.width + e.height);

            auto rock = geology.query_segment_rock(nodes_[e.from_idx].pos, nodes_[e.to_idx].pos, 7.0);
            e.avg_rmr = rock.rmr;
            e.avg_bwi = rock.bwi;
            e.rock_temp_c = rock.rock_temp_c;
            e.ch4_emission_rate = rock.ch4_emission;
            e.support_type = support_from_rmr(rock.rmr);

            if (e.is_ore_heading) {
                e.stope_rings_remaining = 8;
            }

            // Carve initial excavated tunnel volume directly out of the 3D geological block model
            if (e.progress > 0.001 && !e.is_surface) {
                auto ext = geology.excavate_segment(
                    nodes_[e.from_idx].pos, nodes_[e.to_idx].pos,
                    e.width, e.height, 0.0, e.progress, e.is_ore_heading);
                e.excavated_tonnes += ext.tonnage;
                e.excavated_cu_t += ext.tonnage * (ext.cu_pct / 100.0);
                e.excavated_au_oz += (ext.tonnage * ext.au_gpt) / 31.1035;
            }
        }

        if (e.progress >= 0.999 && e.stope_rings_remaining == 0) {
            e.cycle_phase = CyclePhase::COMPLETED;
        }
        edges_.push_back(std::move(e));
    }

    // Seed initial ready muckpiles in two active ore stopes so LHD/Truck haulage starts immediately
    for (const auto& seed_id : {"E_L1_ST1", "E_L2_ST1"}) {
        int ei = find_edge(seed_id);
        if (ei >= 0) {
            auto& e = edges_[ei];
            Vec3 face = nodes_[e.from_idx].pos + (nodes_[e.to_idx].pos - nodes_[e.from_idx].pos) * e.progress;
            auto ext = geology.excavate_stope_ring(face, 10.5, 42.0);
            if (ext.tonnage > 1.0) {
                e.muck_tonnes = ext.tonnage;
                e.muck_cu_pct = ext.cu_pct;
                e.muck_au_gpt = ext.au_gpt;
                e.muck_bwi = ext.bwi;
                e.muck_p80_mm = 165.0;
                e.muck_is_ore = (ext.cu_pct + 0.65 * ext.au_gpt) >= geology.cutoff_cu_eq_pct();
                e.excavated_tonnes += ext.tonnage;
                e.excavated_cu_t += ext.tonnage * (ext.cu_pct / 100.0);
                e.excavated_au_oz += (ext.tonnage * ext.au_gpt) / 31.1035;
                e.cycle_phase = CyclePhase::MUCKING;
                e.cycle_progress = 0.0;
            }
        }
    }

    return !nodes_.empty() && !edges_.empty();
}

int MineOperations::find_node(const std::string& id) const {
    for (int i = 0; i < static_cast<int>(nodes_.size()); ++i) {
        if (nodes_[i].id == id) return i;
    }
    return -1;
}

int MineOperations::find_edge(const std::string& id) const {
    for (int i = 0; i < static_cast<int>(edges_.size()); ++i) {
        if (edges_[i].id == id) return i;
    }
    return -1;
}

bool MineOperations::is_node_reachable_for_vehicles(int target_node_idx) const {
    int portal = find_node("N_PORTAL");
    if (portal < 0 || target_node_idx < 0) return false;
    if (portal == target_node_idx) return true;

    std::vector<bool> vis(nodes_.size(), false);
    std::queue<int> q;
    vis[portal] = true;
    q.push(portal);

    while (!q.empty()) {
        int u = q.front();
        q.pop();
        if (u == target_node_idx) return true;
        for (const auto& e : edges_) {
            if (e.is_vent_raise || e.progress < 0.999) continue;
            if (e.from_idx == u && !vis[e.to_idx]) {
                vis[e.to_idx] = true;
                q.push(e.to_idx);
            } else if (e.to_idx == u && !vis[e.from_idx]) {
                vis[e.from_idx] = true;
                q.push(e.from_idx);
            }
        }
    }
    return false;
}

bool MineOperations::is_heading_ready_for_work(int edge_idx) const {
    if (edge_idx < 0 || edge_idx >= static_cast<int>(edges_.size())) return false;
    const auto& e = edges_[edge_idx];
    if (e.is_surface) return false;
    if (e.progress >= 0.999 && e.stope_rings_remaining <= 0 && e.muck_tonnes <= 0.1) return false;

    // A heading is accessible if either endpoint is already vehicle-reachable from surface portal
    // (or for a ventilation raise, reachable by either endpoint so raises advance as levels open)
    if (e.is_vent_raise) {
        return is_node_reachable_for_vehicles(e.from_idx) ||
               is_node_reachable_for_vehicles(e.to_idx);
    }
    return is_node_reachable_for_vehicles(e.from_idx) || is_node_reachable_for_vehicles(e.to_idx);
}

int MineOperations::nearest_loading_node_for_edge(int edge_idx) const {
    const auto& e = edges_[edge_idx];
    if (is_node_reachable_for_vehicles(e.to_idx)) return e.to_idx;
    if (is_node_reachable_for_vehicles(e.from_idx)) return e.from_idx;
    return find_node("N_PORTAL");
}

std::vector<int> MineOperations::shortest_vehicle_path(int start_idx, int goal_idx) const {
    if (start_idx < 0 || goal_idx < 0) return {};
    if (start_idx == goal_idx) return {start_idx};

    const int n = static_cast<int>(nodes_.size());
    std::vector<double> dist(n, std::numeric_limits<double>::infinity());
    std::vector<int> prev(n, -1);

    using P = std::pair<double, int>;
    std::priority_queue<P, std::vector<P>, std::greater<P>> pq;
    dist[start_idx] = 0.0;
    pq.push({0.0, start_idx});

    while (!pq.empty()) {
        auto [d, u] = pq.top();
        pq.pop();
        if (d > dist[u]) continue;
        if (u == goal_idx) break;

        for (const auto& e : edges_) {
            if (e.is_vent_raise || e.progress < 0.999) continue;
            int v = -1;
            if (e.from_idx == u) v = e.to_idx;
            else if (e.to_idx == u) v = e.from_idx;
            if (v < 0) continue;

            double nd = d + e.length;
            if (nd < dist[v]) {
                dist[v] = nd;
                prev[v] = u;
                pq.push({nd, v});
            }
        }
    }

    if (!std::isfinite(dist[goal_idx])) return {};
    std::vector<int> path;
    for (int cur = goal_idx; cur != -1; cur = prev[cur]) {
        path.push_back(cur);
    }
    std::reverse(path.begin(), path.end());
    return path;
}

void MineOperations::compute_kuz_ram(double rmr, double blast_vol_m3, double explosive_kg,
                                     double& out_x50_mm, double& out_p80_mm) const {
    if (explosive_kg <= 1e-3 || blast_vol_m3 <= 1e-3) {
        out_x50_mm = 110.0;
        out_p80_mm = 190.0;
        return;
    }
    // Rock factor A scales with rock mass rating (6..12)
    double rock_a = std::clamp(4.5 + 0.075 * rmr, 5.5, 11.5);
    double rws = 100.0; // ANFO baseline
    double x50_cm = rock_a * std::pow(blast_vol_m3 / explosive_kg, 0.8)
                  * std::pow(explosive_kg, 1.0 / 6.0)
                  * std::pow(115.0 / rws, 19.0 / 30.0);
    double n_unif = 1.42;
    double p80_cm = x50_cm * std::pow(std::log(5.0) / std::log(2.0), 1.0 / n_unif);
    out_x50_mm = x50_cm * 10.0;
    out_p80_mm = p80_cm * 10.0;
}

void MineOperations::execute_blast(int edge_idx, GeologyModel& geology,
                                   std::vector<ScheduleEvent>& events, double sim_time_s) {
    if (edge_idx < 0 || edge_idx >= static_cast<int>(edges_.size())) return;
    auto& e = edges_[edge_idx];
    if (e.from_idx < 0 || e.to_idx < 0) return;

    ExtractionResult ext;
    double blast_vol_m3 = 0.0;
    bool is_stope_ring = false;

    if (e.progress < 0.999) {
        double adv_m = std::min(4.2, e.length * (1.0 - e.progress));
        double new_prog = std::min(1.0, e.progress + adv_m / e.length);
        ext = geology.excavate_segment(
            nodes_[e.from_idx].pos, nodes_[e.to_idx].pos,
            e.width, e.height, e.progress, new_prog, e.is_ore_heading);
        e.progress = new_prog;
        blast_vol_m3 = e.area * adv_m * (e.is_ore_heading ? 1.8 : 1.0);
    } else if (e.stope_rings_remaining > 0) {
        is_stope_ring = true;
        Vec3 center = nodes_[e.to_idx].pos;
        double target_vol = 68.0; // ~200-230 tonnes stope ring slice
        ext = geology.excavate_stope_ring(center, 13.5, target_vol);
        e.stope_rings_remaining--;
        blast_vol_m3 = target_vol;
    }

    if (ext.tonnage <= 0.1) {
        e.cycle_phase = CyclePhase::COMPLETED;
        return;
    }

    // Powder factor ~ 1.05 kg/m3 adjusted by rock strength
    double pf = std::clamp(0.85 + 0.0045 * ext.rmr, 0.90, 1.35);
    double explosive_kg = blast_vol_m3 * pf;
    double x50_mm = 0.0, p80_mm = 0.0;
    compute_kuz_ram(ext.rmr, blast_vol_m3, explosive_kg, x50_mm, p80_mm);

    e.last_x50_mm = x50_mm;
    e.last_p80_mm = p80_mm;
    e.last_powder_factor = pf;
    e.last_explosive_kg = explosive_kg;
    e.avg_rmr = ext.rmr;
    e.avg_bwi = ext.bwi;
    e.support_type = support_from_rmr(ext.rmr);

    // Accumulate into muckpile with weighted grades
    double old_m = e.muck_tonnes;
    double new_m = old_m + ext.tonnage;
    e.muck_cu_pct = (old_m * e.muck_cu_pct + ext.tonnage * ext.cu_pct) / new_m;
    e.muck_au_gpt = (old_m * e.muck_au_gpt + ext.tonnage * ext.au_gpt) / new_m;
    e.muck_bwi = (old_m * e.muck_bwi + ext.tonnage * ext.bwi) / new_m;
    e.muck_p80_mm = (old_m * e.muck_p80_mm + ext.tonnage * p80_mm) / new_m;
    e.muck_tonnes = new_m;
    e.muck_is_ore = (e.muck_cu_pct + 0.65 * e.muck_au_gpt) >= geology.cutoff_cu_eq_pct();

    e.excavated_tonnes += ext.tonnage;
    e.excavated_cu_t += ext.tonnage * (ext.cu_pct / 100.0);
    e.excavated_au_oz += (ext.tonnage * ext.au_gpt) / 31.1035;

    // Inject toxic blast fume source (CO and NO2) -> requires ventilation clearance!
    e.blast_co_source_m3s += explosive_kg * 0.000038;
    e.blast_no2_source_m3s += explosive_kg * 0.0000038;
    e.co_ppm = std::max(e.co_ppm, 145.0);
    e.no2_ppm = std::max(e.no2_ppm, 12.5);
    e.vent_ok = false;
    e.vent_hold_reason = "Post-Blast Fume Clearance";
    e.cycle_phase = CyclePhase::VENT_CLEAR;
    e.cycle_progress = 0.0;

    ScheduleEvent ev;
    ev.sim_time_s = sim_time_s;
    ev.severity = "INFO";
    ev.category = "BLAST";
    ev.message = (is_stope_ring ? "Stope ring blasted at " : "Round blasted at ") + e.id +
                 " (" + std::to_string(static_cast<int>(std::round(ext.tonnage))) + " t, Cu " +
                 std::to_string(ext.cu_pct).substr(0, 4) + "%, P80 " +
                 std::to_string(static_cast<int>(std::round(p80_mm))) + " mm) -> Vent clearance active";
    events.push_back(std::move(ev));
}

bool MineOperations::prioritize_heading(const std::string& edge_id) {
    int ei = find_edge(edge_id);
    if (ei < 0) return false;
    for (auto& e : edges_) e.priority_boost = false;
    edges_[ei].priority_boost = true;
    return true;
}

bool MineOperations::manual_blast_heading(const std::string& edge_id, GeologyModel& geology,
                                          std::vector<ScheduleEvent>& events, double sim_time_s) {
    int ei = find_edge(edge_id);
    if (ei < 0) return false;
    if (!is_heading_ready_for_work(ei)) return false;
    execute_blast(ei, geology, events, sim_time_s);
    return true;
}

JsonValue MineOperations::layout_json() const {
    JsonValue j = JsonValue::object();
    JsonValue jnodes = JsonValue::array();
    for (const auto& n : nodes_) {
        JsonValue item = JsonValue::object();
        item["id"] = n.id;
        item["name"] = n.name;
        item["x"] = n.pos.x;
        item["y"] = n.pos.y;
        item["z"] = n.pos.z;
        item["type"] = n.type;
        item["is_surface"] = n.is_surface;
        item["pressure_pa"] = n.pressure_pa;
        item["temp_c"] = n.temp_c;
        item["wet_bulb_c"] = n.wet_bulb_c;
        item["rh_pct"] = n.rh_pct;
        item["o2_pct"] = n.o2_pct;
        item["ch4_pct"] = n.ch4_pct;
        item["co_ppm"] = n.co_ppm;
        item["no2_ppm"] = n.no2_ppm;
        jnodes.push_back(std::move(item));
    }

    JsonValue jedges = JsonValue::array();
    for (const auto& e : edges_) {
        JsonValue item = JsonValue::object();
        item["id"] = e.id;
        item["name"] = e.name;
        item["from"] = e.from_id;
        item["to"] = e.to_id;
        item["width"] = e.width;
        item["height"] = e.height;
        item["length"] = e.length;
        item["area"] = e.area;
        item["resistance"] = e.resistance;
        item["progress"] = e.progress;
        item["is_ore_heading"] = e.is_ore_heading;
        item["is_vent_raise"] = e.is_vent_raise;
        item["is_surface"] = e.is_surface;
        item["is_dead_end"] = e.is_dead_end;
        item["aux_fan_id"] = e.aux_fan_id;
        item["stope_rings_remaining"] = e.stope_rings_remaining;
        item["priority_boost"] = e.priority_boost;
        item["avg_rmr"] = e.avg_rmr;
        item["avg_bwi"] = e.avg_bwi;
        item["rock_temp_c"] = e.rock_temp_c;
        item["support_type"] = e.support_type;
        item["excavated_tonnes"] = e.excavated_tonnes;
        item["excavated_cu_t"] = e.excavated_cu_t;
        item["excavated_au_oz"] = e.excavated_au_oz;
        item["cycle_phase"] = cycle_phase_str(e.cycle_phase);
        item["cycle_progress"] = e.cycle_progress;
        item["last_p80_mm"] = e.last_p80_mm;
        item["last_x50_mm"] = e.last_x50_mm;
        item["last_powder_factor"] = e.last_powder_factor;
        item["muck_tonnes"] = e.muck_tonnes;
        item["muck_cu_pct"] = e.muck_cu_pct;
        item["muck_au_gpt"] = e.muck_au_gpt;
        item["muck_is_ore"] = e.muck_is_ore;
        item["airflow_m3s"] = e.airflow_m3s;
        item["velocity_ms"] = e.velocity_ms;
        item["delta_p_pa"] = e.delta_p_pa;
        item["temp_c"] = e.temp_c;
        item["wet_bulb_c"] = e.wet_bulb_c;
        item["rh_pct"] = e.rh_pct;
        item["o2_pct"] = e.o2_pct;
        item["ch4_pct"] = e.ch4_pct;
        item["co_ppm"] = e.co_ppm;
        item["no2_ppm"] = e.no2_ppm;
        item["vent_ok"] = e.vent_ok;
        item["vent_hold_reason"] = e.vent_hold_reason;
        jedges.push_back(std::move(item));
    }

    j["nodes"] = std::move(jnodes);
    j["edges"] = std::move(jedges);
    return j;
}

} // namespace mine
