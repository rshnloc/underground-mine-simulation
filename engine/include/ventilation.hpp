#pragma once

#include "json.hpp"
#include "types.hpp"
#include <vector>

namespace mine {

class VentilationSolver {
public:
    static constexpr double MIN_FACE_VELOCITY_MS = 0.45;
    static constexpr double MAX_CO_PPM = 25.0;
    static constexpr double MAX_NO2_PPM = 3.0;
    static constexpr double MAX_CH4_PCT = 1.0;
    static constexpr double MIN_O2_PCT = 19.5;
    static constexpr double MAX_WET_BULB_C = 28.5;

    static double stull_wet_bulb(double temp_c, double rh_pct);
    static double compute_atkinson_r(const MineEdge& e);

    VentSummary solve(
        double dt_s,
        std::vector<MineNode>& nodes,
        std::vector<MineEdge>& edges,
        const std::vector<Equipment>& equipment);

    JsonValue summary_json(const VentSummary& s) const;

private:
    static bool solve_linear_system(std::vector<std::vector<double>>& A, std::vector<double>& b);
};

} // namespace mine
