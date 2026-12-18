#pragma once

#include <cmath>
#include <string>
#include <vector>

namespace mine {

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    double dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    double norm_sq() const { return x * x + y * y + z * z; }
    double norm() const { return std::sqrt(norm_sq()); }
};

struct Block {
    int id = 0;
    int ix = 0;
    int iy = 0;
    int iz = 0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double size = 8.0;
    double cu_pct = 0.0;
    double au_gpt = 0.0;
    double cu_eq_pct = 0.0;
    double s_pct = 0.0;
    double rmr = 70.0;
    double density = 2.75;
    double bwi = 16.5;
    double tonnage = 0.0;
    double nsr_usd_t = 0.0;
    std::string zone;
    std::string lithology;
    double rock_temp_c = 18.0;
    double ch4_emission = 0.0001;
    double mined_frac = 0.0;  // 0.0 = intact, 1.0 = fully excavated
};

struct DrillholeSample {
    std::string hole_id;
    double collar_x = 0.0;
    double collar_y = 0.0;
    double collar_z = 0.0;
    double from_m = 0.0;
    double to_m = 0.0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double cu_pct = 0.0;
    double au_gpt = 0.0;
    double rmr = 70.0;
    std::string lithology;
};

struct ExtractionResult {
    double tonnage = 0.0;
    double ore_tonnage = 0.0;
    double waste_tonnage = 0.0;
    double cu_pct = 0.0;
    double au_gpt = 0.0;
    double rmr = 70.0;
    double bwi = 16.5;
    double density = 2.75;
    double rock_temp_c = 20.0;
    double ch4_emission = 0.0001;
    int blocks_touched = 0;
};

struct MineNode {
    std::string id;
    std::string name;
    Vec3 pos;
    std::string type;
    bool is_surface = false;

    // Ventilation & Psychrometric node state
    double pressure_pa = 0.0;
    double temp_c = 18.0;
    double wet_bulb_c = 13.5;
    double rh_pct = 55.0;
    double o2_pct = 20.9;
    double ch4_pct = 0.0;
    double co_ppm = 0.0;
    double no2_ppm = 0.0;
};

enum class CyclePhase {
    INACTIVE = 0,
    DRILLING,
    CHARGING,
    BLASTING,
    VENT_CLEAR,
    MUCKING,
    COMPLETED
};

inline const char* cycle_phase_str(CyclePhase p) {
    switch (p) {
        case CyclePhase::INACTIVE: return "INACTIVE";
        case CyclePhase::DRILLING: return "DRILLING";
        case CyclePhase::CHARGING: return "CHARGING";
        case CyclePhase::BLASTING: return "BLASTING";
        case CyclePhase::VENT_CLEAR: return "VENT_CLEAR";
        case CyclePhase::MUCKING: return "MUCKING";
        case CyclePhase::COMPLETED: return "COMPLETED";
    }
    return "INACTIVE";
}

struct MineEdge {
    std::string id;
    std::string name;
    std::string from_id;
    std::string to_id;
    int from_idx = -1;
    int to_idx = -1;

    double width = 5.2;
    double height = 5.0;
    double length = 10.0;
    double area = 26.0;
    double perimeter = 20.4;
    double friction_k = 0.012;
    double resistance = 0.01;
    double regulator_r = 0.0;

    double progress = 0.0;      // 0..1 tunnel advance
    bool is_ore_heading = false;
    bool is_vent_raise = false;
    bool is_surface = false;
    bool is_dead_end = false;
    std::string aux_fan_id;
    int stope_rings_remaining = 0;
    bool priority_boost = false;

    // Geology-coupled properties
    double avg_rmr = 70.0;
    double avg_bwi = 16.5;
    double rock_temp_c = 20.0;
    double ch4_emission_rate = 0.0001;
    std::string support_type = "Spot Rockbolts (2.4m)";
    double excavated_tonnes = 0.0;
    double excavated_cu_t = 0.0;
    double excavated_au_oz = 0.0;

    // Drill / Blast / Muck cycle
    CyclePhase cycle_phase = CyclePhase::INACTIVE;
    double cycle_progress = 0.0;  // 0..1 within current phase
    double last_p80_mm = 180.0;
    double last_x50_mm = 95.0;
    double last_powder_factor = 1.05;
    double last_explosive_kg = 0.0;
    double muck_tonnes = 0.0;
    double muck_cu_pct = 0.0;
    double muck_au_gpt = 0.0;
    double muck_bwi = 16.5;
    double muck_p80_mm = 180.0;
    bool muck_is_ore = false;

    // Blast fume source (m3/s of CO and NO2, exponentially decaying)
    double blast_co_source_m3s = 0.0;
    double blast_no2_source_m3s = 0.0;

    // Ventilation & Gas state
    double airflow_m3s = 0.0;     // Signed: + from->to, - to->from
    double velocity_ms = 0.0;
    double delta_p_pa = 0.0;
    double temp_c = 18.0;
    double wet_bulb_c = 13.5;
    double rh_pct = 55.0;
    double o2_pct = 20.9;
    double ch4_pct = 0.0;
    double co_ppm = 0.0;
    double no2_ppm = 0.0;
    bool vent_ok = true;
    std::string vent_hold_reason;
};

enum class EquipType {
    JUMBO,
    LHD,
    TRUCK,
    MAIN_FAN,
    AUX_FAN,
    CRUSHER,
    MILL
};

inline const char* equip_type_str(EquipType t) {
    switch (t) {
        case EquipType::JUMBO: return "JUMBO";
        case EquipType::LHD: return "LHD";
        case EquipType::TRUCK: return "TRUCK";
        case EquipType::MAIN_FAN: return "MAIN_FAN";
        case EquipType::AUX_FAN: return "AUX_FAN";
        case EquipType::CRUSHER: return "CRUSHER";
        case EquipType::MILL: return "MILL";
    }
    return "UNKNOWN";
}

enum class EquipStatus {
    OPERATING,
    IDLE,
    TRAVELLING,
    MAINTENANCE,
    FAILED,
    VENT_HOLD
};

inline const char* equip_status_str(EquipStatus s) {
    switch (s) {
        case EquipStatus::OPERATING: return "OPERATING";
        case EquipStatus::IDLE: return "IDLE";
        case EquipStatus::TRAVELLING: return "TRAVELLING";
        case EquipStatus::MAINTENANCE: return "MAINTENANCE";
        case EquipStatus::FAILED: return "FAILED";
        case EquipStatus::VENT_HOLD: return "VENT_HOLD";
    }
    return "IDLE";
}

struct Equipment {
    std::string id;
    std::string name;
    EquipType type = EquipType::TRUCK;
    EquipStatus status = EquipStatus::IDLE;

    double health = 100.0;
    double operating_hours = 0.0;
    double mtbf_hours = 120.0;
    double mttr_hours = 1.5;
    double repair_remaining_s = 0.0;

    double power_kw = 150.0;
    double diesel_kw = 0.0;
    double capacity_t = 40.0;
    double speed_ms = 6.0;
    double rpm_ratio = 1.0;

    std::string assigned_edge_id;
    std::string target_node_id;
    std::string current_node_id;

    // 3D motion along tunnel nodes
    std::vector<int> route_nodes;
    size_t route_seg_idx = 0;
    double route_seg_t = 0.0;
    Vec3 pos;
    double heading_rad = 0.0;

    // Load payload
    double carrying_tonnes = 0.0;
    double carrying_cu_pct = 0.0;
    double carrying_au_gpt = 0.0;
    double carrying_bwi = 16.5;
    double carrying_p80_mm = 180.0;
    bool carrying_is_ore = false;

    int trips_completed = 0;
    double tonnes_moved = 0.0;
};

struct ScheduleTask {
    std::string task_id;
    std::string edge_id;
    std::string edge_name;
    std::string operation;
    std::string assigned_equip_id;
    int priority = 1;
    std::string status;  // ACTIVE, QUEUED, VENT_HOLD, DELAYED, COMPLETED
    double est_duration_min = 30.0;
    double remaining_min = 30.0;
    double target_tonnes = 0.0;
};

struct ScheduleEvent {
    double sim_time_s = 0.0;
    std::string severity;   // INFO, WARN, CRITICAL
    std::string category;   // VENTILATION, EQUIPMENT, SCHEDULE, BLAST, PROCESSING
    std::string message;
};

struct VentSummary {
    double total_intake_m3s = 0.0;
    double total_exhaust_m3s = 0.0;
    double main_fan_dp_pa = 0.0;
    double main_fan_power_kw = 0.0;
    double max_co_ppm = 0.0;
    double max_ch4_pct = 0.0;
    double max_no2_ppm = 0.0;
    double max_wet_bulb_c = 15.0;
    double min_o2_pct = 20.9;
    double min_face_vel_ms = 0.0;
    double kirchhoff_max_imbalance_m3s = 0.0;
    int alerts_active = 0;
    std::vector<std::string> alert_reasons;
};

struct PlantState {
    // Buffers
    double rom_stockpile_t = 350.0;
    double rom_cu_pct = 1.45;
    double rom_au_gpt = 0.88;
    double rom_bwi = 15.2;
    double rom_p80_mm = 175.0;

    double crushed_bin_t = 120.0;
    double crushed_cu_pct = 1.45;
    double crushed_au_gpt = 0.88;
    double crushed_bwi = 15.2;

    double waste_dump_t = 0.0;

    // Instantaneous rates
    double crusher_tph = 0.0;
    double mill_tph = 0.0;
    double grind_p80_um = 90.0;
    double bond_kwh_t = 13.5;
    double cu_recovery_pct = 90.0;
    double au_recovery_pct = 82.0;
    double conc_cu_pct = 27.0;
    double tails_cu_pct = 0.15;

    // Cumulative totals
    double total_feed_t = 0.0;
    double total_conc_t = 0.0;
    double total_tails_t = 0.0;
    double total_cu_recovered_t = 0.0;
    double total_au_recovered_oz = 0.0;

    // Economics
    double cu_price_usd_t = 9200.0;
    double au_price_usd_oz = 2350.0;
    double revenue_usd = 0.0;
    double opex_usd = 0.0;
    double net_cash_flow_usd = 0.0;
};

} // namespace mine
