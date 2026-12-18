#include "simulation.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace mine {

bool SimulationEngine::initialize_unlocked() {
    tick_ = 0;
    sim_time_s_ = 0.0;
    last_history_t_ = -100.0;
    events_.clear();
    history_.clear();
    plant_ = PlantState{};

    std::filesystem::path dir(data_dir_);
    if (!geology_.load_block_model_csv((dir / "block_model.csv").string())) {
        return false;
    }
    geology_.load_drillholes_csv((dir / "drillholes.csv").string());

    if (!ops_.load_layout_json((dir / "mine_layout.json").string(), geology_)) {
        return false;
    }

    scheduler_.init_default_fleet(ops_);
    vent_summary_ = vent_solver_.solve(5.0, ops_.nodes(), ops_.edges(), scheduler_.equipment());
    scheduler_.replan(sim_time_s_, ops_, events_, "Initial startup synchronization", false);

    events_.push_back({0.0, "INFO", "SYSTEM",
                       "Underground Mine Simulation initialized: 3D geology, ventilation network, fleet & processing coupled"});
    record_history();
    return true;
}

bool SimulationEngine::initialize(const std::string& data_dir) {
    std::lock_guard<std::mutex> lock(mtx_);
    data_dir_ = data_dir;
    return initialize_unlocked();
}

void SimulationEngine::reset() {
    std::lock_guard<std::mutex> lock(mtx_);
    initialize_unlocked();
}

void SimulationEngine::set_running(bool r) {
    std::lock_guard<std::mutex> lock(mtx_);
    running_ = r;
}

bool SimulationEngine::is_running() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return running_;
}

void SimulationEngine::set_speed(double mult) {
    std::lock_guard<std::mutex> lock(mtx_);
    speed_multiplier_ = std::clamp(mult, 0.25, 40.0);
}

double SimulationEngine::speed() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return speed_multiplier_;
}

void SimulationEngine::trim_events() {
    constexpr size_t MAX_EVENTS = 60;
    if (events_.size() > MAX_EVENTS) {
        events_.erase(events_.begin(), events_.begin() + (events_.size() - MAX_EVENTS));
    }
}

void SimulationEngine::record_history() {
    if (sim_time_s_ - last_history_t_ < 10.0 && !history_.empty()) return;
    last_history_t_ = sim_time_s_;
    HistoryPoint pt;
    pt.sim_time_s = sim_time_s_;
    pt.mined_ore_t = geology_.mined_ore_tonnes();
    pt.rom_stockpile_t = plant_.rom_stockpile_t;
    pt.mill_tph = plant_.mill_tph;
    pt.cu_recovery_pct = plant_.cu_recovery_pct;
    pt.intake_m3s = vent_summary_.total_intake_m3s;
    pt.max_co_ppm = vent_summary_.max_co_ppm;
    pt.max_wet_bulb_c = vent_summary_.max_wet_bulb_c;
    history_.push_back(pt);
    if (history_.size() > 90) history_.pop_front();
}

void SimulationEngine::step(double dt_s) {
    std::lock_guard<std::mutex> lock(mtx_);
    dt_s = std::clamp(dt_s, 0.5, 30.0);
    tick_++;
    sim_time_s_ += dt_s;

    // 1. Solve 3D Ventilation Network, Gas Dilution & Psychrometrics
    vent_summary_ = vent_solver_.solve(dt_s, ops_.nodes(), ops_.edges(), scheduler_.equipment());

    // 2. Step Equipment, Blasting, Excavation, Haulage & Dynamic Rescheduling
    scheduler_.step(dt_s, sim_time_s_, ops_, geology_, plant_, events_);

    // 3. Step Mineral Processing Plant & Economics
    processor_.step(dt_s, plant_, scheduler_.equipment(), vent_summary_);

    trim_events();
    record_history();
}

JsonValue SimulationEngine::handle_command(const JsonValue& cmd) {
    std::lock_guard<std::mutex> lock(mtx_);
    std::string action = cmd.get("action").as_string();
    JsonValue resp = JsonValue::object();
    resp["action"] = action;
    resp["ok"] = true;

    if (action == "play") {
        running_ = true;
    } else if (action == "pause") {
        running_ = false;
    } else if (action == "set_speed") {
        speed_multiplier_ = std::clamp(cmd.get("speed").as_double(1.0), 0.25, 40.0);
    } else if (action == "step") {
        int count = std::clamp(cmd.get("ticks").as_int(1), 1, 200);
        double dt = std::clamp(cmd.get("dt").as_double(5.0), 0.5, 30.0);
        for (int i = 0; i < count; ++i) {
            tick_++;
            sim_time_s_ += dt;
            vent_summary_ = vent_solver_.solve(dt, ops_.nodes(), ops_.edges(), scheduler_.equipment());
            scheduler_.step(dt, sim_time_s_, ops_, geology_, plant_, events_);
            processor_.step(dt, plant_, scheduler_.equipment(), vent_summary_);
            trim_events();
            record_history();
        }
    } else if (action == "reset") {
        initialize_unlocked();
    } else if (action == "fail_equipment") {
        std::string id = cmd.get("id").as_string();
        std::string reason = cmd.has("reason") ? cmd.get("reason").as_string() : "Operator-injected fault";
        bool ok = scheduler_.trigger_failure(id, sim_time_s_, ops_, events_, reason);
        // Re-solve ventilation immediately if a fan failed so UI reflects instant vent response
        vent_summary_ = vent_solver_.solve(1.0, ops_.nodes(), ops_.edges(), scheduler_.equipment());
        scheduler_.replan(sim_time_s_, ops_, events_, id + " failure cascade", false);
        resp["ok"] = ok;
    } else if (action == "repair_equipment") {
        std::string id = cmd.get("id").as_string();
        bool ok = scheduler_.repair_equipment(id, sim_time_s_, ops_, events_);
        vent_summary_ = vent_solver_.solve(1.0, ops_.nodes(), ops_.edges(), scheduler_.equipment());
        scheduler_.replan(sim_time_s_, ops_, events_, id + " repair cascade", false);
        resp["ok"] = ok;
    } else if (action == "set_fan_rpm") {
        std::string id = cmd.get("id").as_string();
        double rpm = cmd.get("rpm_ratio").as_double(1.0);
        bool ok = scheduler_.set_fan_rpm(id, rpm, sim_time_s_, ops_, events_);
        vent_summary_ = vent_solver_.solve(1.0, ops_.nodes(), ops_.edges(), scheduler_.equipment());
        resp["ok"] = ok;
    } else if (action == "set_auto_faults") {
        scheduler_.set_auto_faults(cmd.get("enabled").as_bool(false));
    } else if (action == "blast_heading") {
        std::string eid = cmd.get("edge_id").as_string();
        bool ok = ops_.manual_blast_heading(eid, geology_, events_, sim_time_s_);
        if (ok) {
            vent_summary_ = vent_solver_.solve(1.0, ops_.nodes(), ops_.edges(), scheduler_.equipment());
            scheduler_.replan(sim_time_s_, ops_, events_, "Manual blast at " + eid, true);
        }
        resp["ok"] = ok;
    } else if (action == "prioritize_heading") {
        std::string eid = cmd.get("edge_id").as_string();
        bool ok = ops_.prioritize_heading(eid);
        if (ok) {
            scheduler_.replan(sim_time_s_, ops_, events_, "Priority shifted to " + eid, true);
        }
        resp["ok"] = ok;
    } else if (action == "set_cutoff") {
        double c = std::clamp(cmd.get("cutoff_cu_eq_pct").as_double(0.85), 0.2, 3.0);
        geology_.set_cutoff_cu_eq_pct(c);
    } else if (action == "set_grind_p80") {
        plant_.grind_p80_um = std::clamp(cmd.get("grind_p80_um").as_double(90.0), 45.0, 170.0);
    } else if (action == "set_shift_target") {
        double t = std::clamp(cmd.get("target_tonnes").as_double(1400.0), 200.0, 5000.0);
        scheduler_.set_shift_target_tonnes(t);
        scheduler_.replan(sim_time_s_, ops_, events_, "Shift target updated", true);
    } else if (action == "export_reports") {
        std::string out_dir = cmd.has("export_dir")
            ? cmd.get("export_dir").as_string()
            : (std::filesystem::path(data_dir_) / "exports").string();
        resp["ok"] = write_export_files(out_dir);
        resp["export_dir"] = out_dir;
    } else {
        resp["ok"] = false;
        resp["error"] = "Unknown command action: " + action;
    }

    trim_events();
    return resp;
}

JsonValue SimulationEngine::state_snapshot_json() const {
    std::lock_guard<std::mutex> lock(mtx_);
    JsonValue j = JsonValue::object();
    j["type"] = "state";
    j["tick"] = static_cast<int64_t>(tick_);
    j["sim_time_s"] = sim_time_s_;
    j["running"] = running_;
    j["speed_multiplier"] = speed_multiplier_;

    j["geology_summary"] = geology_.summary_json();

    // Compact mined-block fractions so Three.js updates void blocks cheaply at 10 Hz
    JsonValue mined_arr = JsonValue::array();
    for (const auto& b : geology_.blocks()) {
        if (b.mined_frac >= 0.01) {
            JsonValue pair = JsonValue::array();
            pair.push_back(b.id);
            pair.push_back(b.mined_frac);
            mined_arr.push_back(std::move(pair));
        }
    }
    j["mined_blocks"] = std::move(mined_arr);

    j["mine"] = ops_.layout_json();
    j["ventilation"] = vent_solver_.summary_json(vent_summary_);
    j["fleet"] = scheduler_.fleet_json();
    j["schedule"] = scheduler_.schedule_json();
    j["plant"] = processor_.to_json(plant_);

    JsonValue ev_arr = JsonValue::array();
    for (auto it = events_.rbegin(); it != events_.rend(); ++it) {
        JsonValue item = JsonValue::object();
        item["sim_time_s"] = it->sim_time_s;
        item["severity"] = it->severity;
        item["category"] = it->category;
        item["message"] = it->message;
        ev_arr.push_back(std::move(item));
    }
    j["events"] = std::move(ev_arr);

    JsonValue hist = JsonValue::array();
    for (const auto& h : history_) {
        JsonValue item = JsonValue::object();
        item["t"] = h.sim_time_s;
        item["mined_ore_t"] = h.mined_ore_t;
        item["rom_t"] = h.rom_stockpile_t;
        item["mill_tph"] = h.mill_tph;
        item["cu_rec_pct"] = h.cu_recovery_pct;
        item["intake_m3s"] = h.intake_m3s;
        item["max_co_ppm"] = h.max_co_ppm;
        item["max_wb_c"] = h.max_wet_bulb_c;
        hist.push_back(std::move(item));
    }
    j["history"] = std::move(hist);

    return j;
}

JsonValue SimulationEngine::geology_blocks_json(bool mineralized_only) const {
    std::lock_guard<std::mutex> lock(mtx_);
    JsonValue j = JsonValue::object();
    j["summary"] = geology_.summary_json();
    j["blocks"] = geology_.blocks_json(mineralized_only);
    return j;
}

JsonValue SimulationEngine::drillholes_json() const {
    std::lock_guard<std::mutex> lock(mtx_);
    JsonValue j = JsonValue::object();
    j["drillholes"] = geology_.drillholes_json();
    return j;
}

std::string SimulationEngine::export_production_csv() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream os;
    os << std::fixed << std::setprecision(4);
    os << "metric,value,unit\n";
    os << "sim_time_s," << sim_time_s_ << ",s\n";
    os << "mined_ore_tonnes," << geology_.mined_ore_tonnes() << ",t\n";
    os << "mined_waste_tonnes," << geology_.mined_waste_tonnes() << ",t\n";
    os << "mined_cu_tonnes," << geology_.mined_cu_tonnes() << ",t\n";
    os << "mined_au_oz," << geology_.mined_au_oz() << ",oz\n";
    os << "rom_stockpile_t," << plant_.rom_stockpile_t << ",t\n";
    os << "waste_dump_t," << plant_.waste_dump_t << ",t\n";
    os << "total_feed_t," << plant_.total_feed_t << ",t\n";
    os << "total_conc_t," << plant_.total_conc_t << ",t\n";
    os << "total_tails_t," << plant_.total_tails_t << ",t\n";
    os << "total_cu_recovered_t," << plant_.total_cu_recovered_t << ",t\n";
    os << "total_au_recovered_oz," << plant_.total_au_recovered_oz << ",oz\n";
    os << "cu_recovery_pct," << plant_.cu_recovery_pct << ",%\n";
    os << "au_recovery_pct," << plant_.au_recovery_pct << ",%\n";
    os << "conc_cu_pct," << plant_.conc_cu_pct << ",%\n";
    os << "tails_cu_pct," << plant_.tails_cu_pct << ",%\n";
    os << "revenue_usd," << plant_.revenue_usd << ",USD\n";
    os << "opex_usd," << plant_.opex_usd << ",USD\n";
    os << "net_cash_flow_usd," << plant_.net_cash_flow_usd << ",USD\n";
    os << "replan_count," << scheduler_.replan_count() << ",count\n";
    return os.str();
}

std::string SimulationEngine::export_ventilation_csv() const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream os;
    os << std::fixed << std::setprecision(4);
    os << "edge_id,name,progress,airflow_m3s,velocity_ms,delta_p_pa,resistance,temp_c,wet_bulb_c,co_ppm,no2_ppm,ch4_pct,o2_pct,vent_ok,reason\n";
    for (const auto& e : ops_.edges()) {
        if (e.is_surface) continue;
        os << e.id << ",\"" << e.name << "\"," << e.progress << ','
           << e.airflow_m3s << ',' << e.velocity_ms << ',' << e.delta_p_pa << ','
           << e.resistance << ',' << e.temp_c << ',' << e.wet_bulb_c << ','
           << e.co_ppm << ',' << e.no2_ppm << ',' << e.ch4_pct << ',' << e.o2_pct << ','
           << (e.vent_ok ? 1 : 0) << ",\"" << e.vent_hold_reason << "\"\n";
    }
    return os.str();
}

bool SimulationEngine::write_export_files(const std::string& export_dir) const {
    std::filesystem::path dir(export_dir);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return false;

    bool ok = geology_.export_blocks_csv((dir / "blocks_snapshot.csv").string());
    {
        std::ofstream f(dir / "production_report.csv");
        if (!f.is_open()) return false;
        // Write unlocked directly since caller holds mtx_
        std::ostringstream os;
        os << std::fixed << std::setprecision(4);
        os << "metric,value,unit\n";
        os << "sim_time_s," << sim_time_s_ << ",s\n";
        os << "mined_ore_tonnes," << geology_.mined_ore_tonnes() << ",t\n";
        os << "mined_waste_tonnes," << geology_.mined_waste_tonnes() << ",t\n";
        os << "total_feed_t," << plant_.total_feed_t << ",t\n";
        os << "total_conc_t," << plant_.total_conc_t << ",t\n";
        os << "total_tails_t," << plant_.total_tails_t << ",t\n";
        os << "total_cu_recovered_t," << plant_.total_cu_recovered_t << ",t\n";
        os << "cu_recovery_pct," << plant_.cu_recovery_pct << ",%\n";
        os << "net_cash_flow_usd," << plant_.net_cash_flow_usd << ",USD\n";
        f << os.str();
    }
    {
        std::ofstream f(dir / "ventilation_report.csv");
        if (!f.is_open()) return false;
        f << "edge_id,name,progress,airflow_m3s,velocity_ms,delta_p_pa,resistance,temp_c,wet_bulb_c,co_ppm,no2_ppm,ch4_pct,o2_pct,vent_ok\n";
        for (const auto& e : ops_.edges()) {
            if (e.is_surface) continue;
            f << e.id << ",\"" << e.name << "\"," << e.progress << ','
              << e.airflow_m3s << ',' << e.velocity_ms << ',' << e.delta_p_pa << ','
              << e.resistance << ',' << e.temp_c << ',' << e.wet_bulb_c << ','
              << e.co_ppm << ',' << e.no2_ppm << ',' << e.ch4_pct << ',' << e.o2_pct << ','
              << (e.vent_ok ? 1 : 0) << '\n';
        }
    }
    return ok;
}

} // namespace mine
