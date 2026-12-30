#pragma once
#include "starfox/assets/shape.hpp"
#include "starfox/simulation/all_range.hpp"

namespace starfox::render {
// Original presentation mesh. No animation accumulator or gameplay mutation:
// the same pilot/tick/turn input always produces the same articulated geometry.
// turn is a presentation-only signed yaw step (-1024..1024), inferred from
// adjacent snapshots. Moving walkers keep their ordinary forward/reverse gait.
assets::Shape walker_model(const simulation::AllRangePilot& pilot,
    std::uint64_t ticks,const simulation::TrigTables& trig,unsigned player,int turn=0);
// Height-driven deployment is reconstructible from any checkpoint.
double walker_deployment(const simulation::AllRangePilot&,const simulation::ArenaTerrain&);
assets::Shape folding_ship_model(const assets::Shape&,double deployment);
assets::Shape deploying_walker_model(const assets::Shape&,double deployment);
}
