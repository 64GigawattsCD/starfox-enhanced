#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include <optional>
#include <string>
#include <string_view>
#include "starfox/simulation/arena_ship.hpp"

namespace starfox::simulation {
using StrategyPoint=std::array<std::int32_t,2>;
struct InterceptionThreat {
    std::uint16_t id{},mission{};
    StrategyPoint start{};
    std::uint32_t launch_tick{};
    std::uint16_t speed{1},damage{10};
    bool operator==(const InterceptionThreat&) const = default;
};
struct InterceptionCrew {
    std::array<std::string,4> names; // Initial P1/P2, then their owned reserves.
    ArenaShips reserves{};
    bool operator==(const InterceptionCrew&) const = default;
};
struct InterceptionDefinition {
    StrategyPoint home{},fleet_start{};
    std::uint16_t home_health{100},fleet_speed{8},contact_radius{16};
    std::vector<InterceptionThreat> threats;
    ArenaShips ships{};
    bool lock_on{};
    std::optional<InterceptionCrew> crew;
    bool operator==(const InterceptionDefinition&) const = default;
};
enum class ThreatStatus : std::uint8_t { dormant,approaching,engaged,destroyed,impacted };
struct InterceptionContact {
    StrategyPoint position{};
    ThreatStatus status{ThreatStatus::dormant};
    bool operator==(const InterceptionContact&) const = default;
};
struct InterceptionState {
    InterceptionDefinition definition; // Exact scenario ownership for restore.
    std::vector<InterceptionContact> contacts;
    StrategyPoint fleet{};
    std::uint64_t ticks{};
    std::uint16_t home_health{},selected{},engaged{},retreat_ticks{};
    bool won{},lost{};
    std::array<bool,2> reserve_selected{};
    bool operator==(const InterceptionState&) const = default;
};
inline ArenaShips active_ships(const InterceptionState& state) {
    auto ships=state.definition.ships;
    if(state.definition.crew)for(unsigned p=0;p<2;++p)
        if(state.reserve_selected[p])ships[p]=state.definition.crew->reserves[p];
    return ships;
}
inline std::string_view active_pilot_name(const InterceptionState& state,unsigned player) {
    if(!state.definition.crew || player>=2)return {};
    return state.definition.crew->names[player+(state.reserve_selected[player]?2:0)];
}
// One shared co-op fleet. Call once per fixed simulation tick, including while
// its encounter runs. No presentation, wall-clock or audio inputs are consumed.
class Interception {
public:
    explicit Interception(InterceptionDefinition definition);
    [[nodiscard]] const InterceptionState& state() const noexcept {return state_;}
    bool select(std::uint16_t threat); // 0 cancels travel; cannot redirect a fight.
    bool switch_wingman(unsigned player);
    bool resolve(bool victory); // Encounter adapter reports outcome exactly once.
    void tick(bool paused=false);
    void restore(const InterceptionState& state);
private:
    InterceptionState state_;
    void finish();
};
}
