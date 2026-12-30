#pragma once
#include "starfox/assets/shape.hpp"
#include "starfox/simulation/arena_terrain.hpp"

namespace starfox::render {
// Original mesh, using exactly the surface sampler's vertices and B-C diagonal.
assets::Shape arena_terrain_model(const simulation::ArenaTerrain& terrain);
}
