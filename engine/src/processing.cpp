#include "processing.hpp"

#include <algorithm>
#include <cmath>

namespace mine {

void MineralProcessor::step(double dt_s, PlantState& plant, const std::vector<Equipment>& equipment,
                            const VentSummary& vent) {
    bool crusher_ok = false;
    bool mill_ok = false;
    double total_elec_kw = vent.main_fan_power_kw;
    double total_diesel_kw = 0.0;

    for (const auto& eq : equipment) {
        bool running = (eq.status == EquipStatus::OPERATING || eq.status == EquipStatus::TRAVELLING);
        if (eq.type == EquipType::CRUSHER) crusher_ok = running;
        if (eq.type == EquipType::MILL) mill_ok = running;
        if (running) {
            if (eq.diesel_kw > 0.0) total_diesel_kw += eq.diesel_kw * 0.55;
            else if (eq.type != EquipType::MAIN_FAN) total_elec_kw += eq.power_kw * 0.75;
        }
    }

    const double dt_h = dt_s / 3600.0;

    // 1. Primary Jaw Crusher: ROM Stockpile -> Crushed Surge Bin
    if (crusher_ok && plant.rom_stockpile_t > 0.1 && plant.crushed_bin_t < 600.0) {
        // Finer blast P80 increases crusher throughput
        double p80_factor = std::clamp(175.0 / std::max(85.0, plant.rom_p80_mm), 0.72, 1.15);
        double bwi_factor = std::clamp(16.0 / std::max(10.0, plant.rom_bwi), 0.85, 1.12);
        plant.crusher_tph = 125.0 * p80_factor * bwi_factor;

        double crush_t = std::min({plant.crusher_tph * dt_h, plant.rom_stockpile_t, 600.0 - plant.crushed_bin_t});
        if (crush_t > 1e-6) {
            double old_bin = plant.crushed_bin_t;
            double new_bin = old_bin + crush_t;
            plant.crushed_cu_pct = (old_bin * plant.crushed_cu_pct + crush_t * plant.rom_cu_pct) / new_bin;
            plant.crushed_au_gpt = (old_bin * plant.crushed_au_gpt + crush_t * plant.rom_au_gpt) / new_bin;
            plant.crushed_bwi = (old_bin * plant.crushed_bwi + crush_t * plant.rom_bwi) / new_bin;
            plant.crushed_bin_t = new_bin;
            plant.rom_stockpile_t -= crush_t;
        }
    } else {
        plant.crusher_tph = 0.0;
    }

    // 2. SAG/Ball Mill Grinding & Flotation Circuit: Crushed Surge Bin -> Concentrate + Tailings
    if (mill_ok && plant.crushed_bin_t > 0.1) {
        // Bond's Law: F80 = 14000 um (14 mm), P80 = plant.grind_p80_um (~90 um)
        double f80_um = 14000.0;
        double p80_um = std::clamp(plant.grind_p80_um, 45.0, 180.0);
        plant.bond_kwh_t = 10.0 * plant.crushed_bwi * (1.0 / std::sqrt(p80_um) - 1.0 / std::sqrt(f80_um));

        // 1150 kW grinding mill capacity -> throughput = power / W
        double cap_tph = std::clamp(1150.0 / std::max(6.0, plant.bond_kwh_t), 45.0, 115.0);
        double feed_t = std::min(cap_tph * dt_h, plant.crushed_bin_t);
        plant.mill_tph = feed_t / std::max(1e-9, dt_h);

        if (feed_t > 1e-6) {
            plant.crushed_bin_t -= feed_t;

            // Flotation kinetics recovery model
            double grind_factor = std::clamp(1.0 - 0.0022 * (p80_um - 90.0), 0.72, 1.03);
            double grade_factor = std::min(1.02, 0.90 + 0.045 * std::log1p(plant.crushed_cu_pct));
            double cu_rec = std::clamp(0.915 * grind_factor * grade_factor, 0.55, 0.955);
            double au_rec = std::clamp(0.84 * grind_factor * grade_factor, 0.45, 0.91);

            plant.cu_recovery_pct = cu_rec * 100.0;
            plant.au_recovery_pct = au_rec * 100.0;

            double cu_in_feed_t = feed_t * (plant.crushed_cu_pct / 100.0);
            double cu_rec_t = cu_in_feed_t * cu_rec;
            double conc_grade_pct = std::clamp(std::max(plant.crushed_cu_pct + 5.0, 27.0), 15.0, 32.0);
            double conc_t = std::min(feed_t * 0.45, cu_rec_t / (conc_grade_pct / 100.0));
            double tails_t = feed_t - conc_t;
            double tails_cu_t = cu_in_feed_t - cu_rec_t;

            plant.conc_cu_pct = (conc_t > 1e-7) ? (cu_rec_t / conc_t) * 100.0 : conc_grade_pct;
            plant.tails_cu_pct = (tails_t > 1e-7) ? (tails_cu_t / tails_t) * 100.0 : 0.0;

            double au_rec_oz = (feed_t * plant.crushed_au_gpt * au_rec) / 31.1035;

            plant.total_feed_t += feed_t;
            plant.total_conc_t += conc_t;
            plant.total_tails_t += tails_t;
            plant.total_cu_recovered_t += cu_rec_t;
            plant.total_au_recovered_oz += au_rec_oz;

            double step_rev = cu_rec_t * plant.cu_price_usd_t * 0.965
                            + au_rec_oz * plant.au_price_usd_oz * 0.95;
            double processing_cost = feed_t * 14.5;
            double mining_cost = feed_t * 28.0;
            plant.revenue_usd += step_rev;
            plant.opex_usd += processing_cost + mining_cost;
        }
    } else {
        plant.mill_tph = 0.0;
    }

    // Power & diesel fuel opex ($0.11/kWh electric, $0.28/kWh diesel eq.)
    plant.opex_usd += (total_elec_kw * 0.11 + total_diesel_kw * 0.28) * dt_h;
    plant.net_cash_flow_usd = plant.revenue_usd - plant.opex_usd;
}

JsonValue MineralProcessor::to_json(const PlantState& p) const {
    JsonValue j = JsonValue::object();
    j["rom_stockpile_t"] = p.rom_stockpile_t;
    j["rom_cu_pct"] = p.rom_cu_pct;
    j["rom_au_gpt"] = p.rom_au_gpt;
    j["rom_bwi"] = p.rom_bwi;
    j["rom_p80_mm"] = p.rom_p80_mm;
    j["crushed_bin_t"] = p.crushed_bin_t;
    j["crushed_cu_pct"] = p.crushed_cu_pct;
    j["crushed_au_gpt"] = p.crushed_au_gpt;
    j["crushed_bwi"] = p.crushed_bwi;
    j["waste_dump_t"] = p.waste_dump_t;
    j["crusher_tph"] = p.crusher_tph;
    j["mill_tph"] = p.mill_tph;
    j["grind_p80_um"] = p.grind_p80_um;
    j["bond_kwh_t"] = p.bond_kwh_t;
    j["cu_recovery_pct"] = p.cu_recovery_pct;
    j["au_recovery_pct"] = p.au_recovery_pct;
    j["conc_cu_pct"] = p.conc_cu_pct;
    j["tails_cu_pct"] = p.tails_cu_pct;
    j["total_feed_t"] = p.total_feed_t;
    j["total_conc_t"] = p.total_conc_t;
    j["total_tails_t"] = p.total_tails_t;
    j["total_cu_recovered_t"] = p.total_cu_recovered_t;
    j["total_au_recovered_oz"] = p.total_au_recovered_oz;
    j["cu_price_usd_t"] = p.cu_price_usd_t;
    j["au_price_usd_oz"] = p.au_price_usd_oz;
    j["revenue_usd"] = p.revenue_usd;
    j["opex_usd"] = p.opex_usd;
    j["net_cash_flow_usd"] = p.net_cash_flow_usd;
    return j;
}

} // namespace mine
