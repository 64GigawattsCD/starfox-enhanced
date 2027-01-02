#pragma once
#include "starfox/simulation/interception.hpp"
#include "starfox/simulation/arena_combat.hpp"

namespace starfox::simulation {
struct InterceptionMission {
    std::uint16_t id{};
    ArenaTerrain terrain;
    ArenaInterior interior;
    std::optional<ArenaBossProgram> program;
    bool operator==(const InterceptionMission&) const = default;
};
struct InterceptionSessionState {
    std::vector<InterceptionMission> missions;
    InterceptionState strategy;
    std::optional<ArenaCombatState> arena;
    bool operator==(const InterceptionSessionState&) const = default;
};
enum class InterceptionOutcome { cleared,defeated,home_lost };
struct InterceptionEvent {
    InterceptionOutcome outcome{};
    std::uint16_t threat{},mission{};
    std::uint64_t encounter_ticks{};
    std::array<std::uint32_t,2> damage{};
    std::array<std::uint16_t,2> health{};
    bool operator==(const InterceptionEvent&) const = default;
};
// Owns both clocks. Hosts must not tick the strategy or arena independently.
// Events are emitted once on transition and are not replayed by restore.
class InterceptionSession {
public:
    InterceptionSession(InterceptionDefinition strategy,std::vector<InterceptionMission> missions);
    bool select(std::uint16_t threat) {return strategy_.select(threat);}
    bool switch_wingman(unsigned player) {return strategy_.switch_wingman(player);}
    std::optional<InterceptionEvent> tick(const std::array<AllRangeControls,2>& controls,
        const std::array<bool,2>& firing,const TrigTables& trig,bool paused=false);
    [[nodiscard]] const InterceptionState& strategy() const noexcept {return strategy_.state();}
    [[nodiscard]] const ArenaCombat* arena() const noexcept {return arena_?&*arena_:nullptr;}
    [[nodiscard]] InterceptionSessionState snapshot() const;
    void restore(const InterceptionSessionState& state);
private:
    Interception strategy_;
    std::vector<InterceptionMission> missions_;
    std::optional<ArenaCombat> arena_;
    const InterceptionMission& mission(std::uint16_t threat) const;
};
}
