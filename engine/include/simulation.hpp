#pragma once

#include "geology.hpp"
#include "json.hpp"
#include "mining.hpp"
#include "processing.hpp"
#include "scheduler.hpp"
#include "types.hpp"
#include "ventilation.hpp"
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace mine {

struct HistoryPoint {
    double sim_time_s = 0.0;
    double mined_ore_t = 0.0;
    double rom_stockpile_t = 0.0;
    double mill_tph = 0.0;
    double cu_recovery_pct = 0.0;
    double intake_m3s = 0.0;
    double max_co_ppm = 0.0;
    double max_wet_bulb_c = 0.0;
};

class SimulationEngine {
public:
    bool initialize(const std::string& data_dir);

    void step(double dt_s = 5.0);
    void reset();

    void set_running(bool r);
    bool is_running() const;
    void set_speed(double mult);
    double speed() const;

    JsonValue handle_command(const JsonValue& cmd);
    JsonValue state_snapshot_json() const;
    JsonValue geology_blocks_json(bool mineralized_only = true) const;
    JsonValue drillholes_json() const;
    std::string export_production_csv() const;
    std::string export_ventilation_csv() const;
    bool write_export_files(const std::string& export_dir) const;

private:
    mutable std::mutex mtx_;
    std::string data_dir_;

    GeologyModel geology_;
    MineOperations ops_;
    VentilationSolver vent_solver_;
    ProductionScheduler scheduler_;
    MineralProcessor processor_;

    VentSummary vent_summary_;
    PlantState plant_;
    std::vector<ScheduleEvent> events_;
    std::deque<HistoryPoint> history_;

    uint64_t tick_ = 0;
    double sim_time_s_ = 0.0;
    bool running_ = true;
    double speed_multiplier_ = 1.0;
    double last_history_t_ = -100.0;

    bool initialize_unlocked();
    void trim_events();
    void record_history();
};

} // namespace mine
