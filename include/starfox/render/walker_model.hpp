#pragma once
#include "starfox/assets/shape.hpp"
#include "starfox/simulation/all_range.hpp"

namespace starfox::render {
// Original presentation mesh. No animation accumulator or gameplay mutation:
// the same pilot/tick snapshot always produces the same articulated geometry.
assets::Shape walker_model(const simulation::AllRangePilot& pilot,
    std::uint64_t ticks,const simulation::TrigTables& trig,unsigned player);
}
