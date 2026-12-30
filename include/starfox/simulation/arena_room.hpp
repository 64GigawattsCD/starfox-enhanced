#pragma once
#include "starfox/simulation/arena_interior.hpp"
namespace starfox::simulation {
// Original flat-ground training room. Two separate low entrances lead from
// the fixed combat spawn apron to a tall sentry chamber. World units, Y up=-.
inline ArenaInterior training_interior() {
    return {{{1,{-700,-600,-1000},{-88,0,-984}},
        {2,{-8,-600,-1000},{8,0,-984}},
        {3,{88,-600,-1000},{700,0,-984}},
        {4,{-88,-600,-1000},{-8,-70,-984}},
        {5,{8,-600,-1000},{88,-70,-984}},
        {6,{-716,-600,-1000},{-700,0,416}},
        {7,{700,-600,-1000},{716,0,416}},
        {8,{-700,-600,400},{700,0,416}},
        {9,{-700,-600,-984},{700,-560,400}}}};
}
}
