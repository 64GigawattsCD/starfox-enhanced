#pragma once

#include "starfox/render/software_renderer.hpp"
#include "starfox/simulation/all_range.hpp"

#include <span>

namespace starfox::render {

// World-space actor snapshot. Shape storage must outlive preparation and draw.
// Positions use the flight core's Q8 units; rotation is independent of camera.
struct AllRangeInstance {
    const assets::Shape* shape{};
    std::uint32_t id{};
    std::array<std::int32_t, 3> position{};
    std::uint16_t yaw{};
    std::int16_t pitch{}, bank{};
    double scale{1};
};

struct AllRangeDraw {
    const assets::Shape* shape{};
    std::uint32_t id{};
    RenderPose pose;
};

struct AllRangeView {
    std::array<double, 3> camera{};
    // Unit vectors in world space: camera right, down, forward.
    std::array<std::array<double, 3>, 3> axes{};
    std::vector<AllRangeDraw> draws; // far to near, then stable actor ID
};

[[nodiscard]] AllRangeInstance all_range_pilot_instance(
    const assets::Shape& shape, std::uint32_t id, const simulation::AllRangePilot& pilot);

// Pure presentation: no mutation of flight, actor lifetimes or native RAM.
// Every actor is prepared independently for each pilot. Near-plane clipping is
// left to the existing shape renderer, including objects crossing the camera.
// Nonempty interiors retract the chase arm with an eight-unit clearance box,
// preserving a verified unobstructed segment to the pilot. Empty layouts retain
// the original camera calculation exactly. When supplied as 1 or 2, the camera
// pilot ID hides only its own shell/chassis if an interior arm retracts below
// 200 units, avoiding a ship filling the view. Other actors remain visible.
[[nodiscard]] AllRangeView prepare_all_range_view(
    const simulation::AllRangePilot& pilot, std::span<const AllRangeInstance> actors,
    const simulation::TrigTables& trig, const simulation::ArenaTerrain* terrain = nullptr,
    const simulation::ArenaInterior* interior = nullptr, std::uint32_t camera_pilot_id = 0);

// Each caller-owned target is one 224x192 pilot view. Keeping the surfaces
// separate prevents one pilot's clipping, draw order or HUD affecting the other.
void draw_all_range_view(const AllRangeView& view, Framebuffer& target);

} // namespace starfox::render
