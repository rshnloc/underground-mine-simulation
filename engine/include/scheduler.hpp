#pragma once

#include "geology.hpp"
#include "json.hpp"
#include "mining.hpp"
#include "types.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace mine {

class ProductionScheduler {
public:
    void init_default_fleet(const MineOperations& ops);

    void step(double dt_s, double sim_time_s, MineOperations& ops, GeologyModel& geology,
              PlantState& plant, std::vector<ScheduleEvent>& events);

    void replan(double sim_time_s, MineOperations& ops, std::vector<ScheduleEvent>& events,
                const std::string& reason, bool record_event = true);

    bool trigger_failure(const std::string& equip_id, double sim_time_s, MineOperations& ops,
                         std::vector<ScheduleEvent>& events, const std::string& reason = "Simulated mechanical fault");
    bool repair_equipment(const std::string& equip_id, double sim_time_s, MineOperations& ops,
                          std::vector<ScheduleEvent>& events);
    bool set_fan_rpm(const std::string& equip_id, double rpm_ratio, double sim_time_s,
                     MineOperations& ops, std::vector<ScheduleEvent>& events);

    void set_auto_faults(bool enabled) { auto_faults_enabled_ = enabled; }
    bool auto_faults() const { return auto_faults_enabled_; }
    void set_shift_target_tonnes(double t) { shift_target_tonnes_ = t; }
    double shift_target_tonnes() const { return shift_target_tonnes_; }

    std::vector<Equipment>& equipment() { return equipment_; }
    const std::vector<Equipment>& equipment() const { return equipment_; }
    const std::vector<ScheduleTask>& tasks() const { return tasks_; }

    int replan_count() const { return replan_count_; }
    const std::string& last_replan_reason() const { return last_replan_reason_; }
    double forecast_shift_tonnes() const { return forecast_shift_tonnes_; }

    JsonValue fleet_json() const;
    JsonValue schedule_json() const;

private:
    std::vector<Equipment> equipment_;
    std::vector<ScheduleTask> tasks_;
    bool auto_faults_enabled_ = false;
    bool schedule_dirty_ = true;
    int replan_count_ = 0;
    std::string last_replan_reason_ = "Initial shift plan";
    double shift_target_tonnes_ = 1400.0;
    double forecast_shift_tonnes_ = 1400.0;
    double last_replan_check_s_ = 0.0;
    uint64_t rng_state_ = 0x517cc1b727220a95ULL;
    std::unordered_map<std::string, bool> prev_vent_ok_;

    double rand_uniform();
    void move_equipment_along_route(Equipment& eq, double dt_s, const MineOperations& ops);
    void assign_route(Equipment& eq, int target_node_idx, const MineOperations& ops);
    int find_equipment_idx(const std::string& id) const;
};

} // namespace mine
