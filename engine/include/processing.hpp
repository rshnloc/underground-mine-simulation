#pragma once

#include "json.hpp"
#include "types.hpp"
#include <vector>

namespace mine {

class MineralProcessor {
public:
    void step(double dt_s, PlantState& plant, const std::vector<Equipment>& equipment,
              const VentSummary& vent);

    JsonValue to_json(const PlantState& plant) const;
};

} // namespace mine
