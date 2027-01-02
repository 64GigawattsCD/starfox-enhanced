#pragma once
#include "starfox/simulation/arena_combat.hpp"
#include <optional>
namespace starfox::render {
struct ArenaMechPose {
    std::uint32_t id{};
    simulation::DockPoint position{};
    std::uint16_t yaw{};
    bool blended{};
    std::uint16_t aim_yaw{};
    std::int16_t gun_pitch{};
};
struct ArenaVisualState {
    simulation::AllRangeState flight;
    std::optional<simulation::ArenaCombatState> combat;
    std::optional<simulation::AllRangeState> previous;
    std::array<bool,2> blend_pilot{};
    double alpha{1};
    std::vector<ArenaMechPose> mechs;
    std::optional<std::array<std::int32_t,3>> boss_position;
    std::array<int,2> walker_turn{},previous_walker_turn{};
};
// Presentation-owned history. Never saved or fed back to simulation. Missed
// ticks, changed scene identity and discontinuities discard interpolation.
class ArenaPresentation {
public:
    void observe(const simulation::AllRangeState&,const simulation::ArenaCombatState* = nullptr,
                 std::uint64_t scene=0,bool snap=false,
                 const std::array<simulation::ArenaMotion,2>* motions=nullptr);
    [[nodiscard]] ArenaVisualState sample(double alpha) const;
private:
    std::optional<simulation::AllRangeState> current_,previous_;
    std::optional<simulation::ArenaCombatState> combat_,previous_combat_;
    std::uint64_t scene_{};
    std::array<int,2> walker_turn_{},previous_walker_turn_{};
    std::array<std::optional<simulation::ArenaMotion>,2> motions_{};
};
}
