#pragma once
#include "starfox/assets/shape.hpp"
#include "starfox/simulation/arena_interior.hpp"
namespace starfox::render {
struct ArenaInteriorSurface {
    assets::Shape shape;
    std::array<std::int32_t,3> position{};
    std::uint32_t id{};
};
// Six independently depth-sorted surfaces per authored box. Stable IDs occupy
// 2048 + solid ID * 6 + side, outside pilots, shots, terrain and deployment.
std::vector<ArenaInteriorSurface> arena_interior_surfaces(const simulation::ArenaInterior& interior);
}
