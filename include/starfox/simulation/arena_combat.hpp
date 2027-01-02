#pragma once
#include "starfox/simulation/all_range.hpp"
#include "starfox/simulation/arena_boss.hpp"
#include <optional>
#include "starfox/simulation/arena_ground_controller.hpp"

namespace starfox::simulation {
struct ArenaShot {
    std::array<std::int32_t,3> position{}, velocity{};
    std::uint16_t life{};
    std::uint8_t owner{}; // 0/1 pilots, 2 sentry; zero life means inactive
    std::uint8_t lock_target{}; // 0 normal; 1 core; 2..5 authored weak-point index + 2
    bool operator==(const ArenaShot&) const = default;
};
struct ArenaLockState {
    std::uint8_t target{},charge{};
    bool operator==(const ArenaLockState&) const = default;
};
inline constexpr unsigned arena_lock_ticks=10;
struct ArenaMechState {
    std::vector<DockSite> sites;
    std::array<DockPoint,2> spawn{};
    std::vector<std::uint8_t> controller;
    bool operator==(const ArenaMechState&) const = default;
};
struct ArenaCombatState {
    std::optional<ArenaMechState> mechs;
    AllRangeState flight;
    std::array<ArenaShot,128> shots{};
    std::array<std::uint16_t,2> health{100,100};
    std::array<std::uint16_t,2> invulnerability{}, respawn{}, fire_delay{};
    std::array<std::uint8_t,2> reserves{2,2};
    std::array<std::uint32_t,2> damage_dealt{}, damage_received{}, shots_fired{};
    std::uint16_t boss_health{240}, boss_delay{20};
    std::uint8_t boss_target{};
    std::uint64_t clear_tick{};
    bool lost{};
    std::optional<ArenaBossProgram> boss_program;
    ArenaBossRuntime boss_runtime;
    std::array<std::uint16_t,4> weak_point_health{};
    bool lock_on{};
    std::array<ArenaLockState,2> locks{};
    bool operator==(const ArenaCombatState&) const = default;
};
class ArenaCombat {
public:
    static constexpr std::array<std::int32_t,3> boss_position{0,-256*256,0};
    explicit ArenaCombat(ArenaTerrain terrain = {}, ArenaInterior interior = {},
        std::optional<ArenaBossProgram> program = std::nullopt,ArenaShips ships = {},bool lock_on=false,
        std::vector<DockSite> mechs = {},std::optional<std::array<DockPoint,2>> entry = std::nullopt);
    static std::array<std::int32_t,3> sentry_position(const ArenaTerrain& terrain) noexcept;
    void tick(const std::array<AllRangeControls,2>& controls,
              const std::array<bool,2>& firing, const TrigTables& trig, bool paused=false,
              const std::array<std::uint32_t,2>& dock_targets = {},
              const std::array<ArenaTurretControls,2>& turret = {});
    [[nodiscard]] const ArenaCombatState& state() const noexcept { return state_; }
    [[nodiscard]] std::optional<DockBodyKind> occupied_body_kind(unsigned player) const noexcept {
        if(!mechs_ || player>=2)return std::nullopt;
        const auto& world=mechs_->world();const auto id=world.ownership().cores[player].body;
        for(const auto& site:world.sites())if(site.body.id==id)return site.body.kind;
        return std::nullopt;
    }
    void restore(const ArenaCombatState& state);
    [[nodiscard]] std::array<std::uint32_t,2> dock_targets() const;
    [[nodiscard]] const std::array<ArenaMotion,2>& motions() const noexcept { return motions_; }
private:
    AllRangeFlight flight_;
    std::optional<ArenaGroundController> mechs_;
    void sync_mechs();
    ArenaCombatState state_;
    std::array<ArenaMotion,2> motions_{}; // transient; reset by restore, never saved
    void hurt(unsigned player, unsigned damage);
    void tick_boss_program(const std::array<std::int32_t,3>& boss);
    void sync_boss_phase();
    bool spawn(ArenaShot shot);
};
} // namespace starfox::simulation
