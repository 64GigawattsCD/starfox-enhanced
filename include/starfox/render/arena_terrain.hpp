#pragma once
#include "starfox/assets/shape.hpp"
#include "starfox/simulation/arena_terrain.hpp"

namespace starfox::render {
// Original mesh, using exactly the surface sampler's vertices and B-C diagonal.
assets::Shape arena_terrain_model(const simulation::ArenaTerrain& terrain);
struct ArenaTerrainPatch {
    assets::Shape shape;
    std::array<std::int32_t,3> position{}; // Q8 centroid
};
// Independent triangles for the arena painter ordering; the whole landscape
// cannot share one sort depth without painting over its own pilots.
std::vector<ArenaTerrainPatch> arena_terrain_patches(const simulation::ArenaTerrain& terrain);
}
