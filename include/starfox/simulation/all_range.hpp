#pragma once

#include "starfox/simulation/math.hpp"
#include "starfox/simulation/arena_terrain.hpp"
#include "starfox/simulation/arena_interior.hpp"
#include "starfox/simulation/arena_ship.hpp"

#include <array>
#include <cstdint>

namespace starfox::simulation {

// Experimental mechanics core, not a cartridge strategy replacement. Call once
// per 20 Hz gameplay tick; presentation must never advance this state.
struct AllRangeControls {
    std::int8_t yaw{};   // -1 left, +1 right; larger values are clamped
    std::int8_t pitch{}; // -1 climb, +1 descend (native positive Y is down)
    bool boost{};
    bool brake{};
    bool connected{true}; // disconnected pilots cruise with neutral controls
    bool transform{}; // held state; the simulation owns the independent press edge
    bool lock{}; // combat-only held targeting control; ignored by flight physics
};

enum class ArenaVehicle : std::uint8_t { flight, landing, walker, taking_off };
struct AllRangePilot {
    // Q8 world coordinates. Y is negative above the arena floor.
    std::array<std::int32_t, 3> position{};
    std::uint16_t yaw{}; // one turn = 65536; zero faces positive Z
    std::int16_t pitch{};
    std::int16_t bank{};
    std::int32_t speed{24 * 256}; // Q8 distance per simulation tick
    std::uint8_t boost_energy{40};
    bool active{true};
    ArenaVehicle vehicle{ArenaVehicle::flight};
    bool transform_held{};
    ArenaShip ship{ArenaShip::balanced};
    bool operator==(const AllRangePilot&) const = default;
};

// Shared source-tick ground handling for the legacy walker and docked mech
// controllers. The pilot is a validated ground-contact proxy, not a transform.
void advance_ground_controls(AllRangePilot& pilot,const AllRangeControls& input,
    const TrigTables& trig,std::int32_t horizontal_limit_q8,const ArenaTerrain& terrain);

struct AllRangeState {
    std::array<AllRangePilot, 2> pilots{};
    std::uint64_t ticks{};
    ArenaTerrain terrain{};
    ArenaInterior interior{};
    bool operator==(const AllRangeState&) const = default;
};

struct AllRangeBounds {
    std::int32_t half_width{4096}; // world units; square X/Z arena
    std::int32_t height{2048};
};

class AllRangeFlight {
public:
    explicit AllRangeFlight(unsigned players = 2, AllRangeBounds bounds = {}, ArenaTerrain terrain = {},ArenaInterior interior = {},ArenaShips ships = {});
    void tick(const std::array<AllRangeControls, 2>& controls,
              const TrigTables& trig, bool paused = false);
    [[nodiscard]] const AllRangeState& state() const noexcept { return state_; }
    static constexpr std::array<std::int32_t,3> body_half_extent{24*256,24*256,24*256};
    [[nodiscard]] const std::array<ArenaMotion,2>& motions() const noexcept {return motions_;}
    [[nodiscard]] unsigned players() const noexcept { return players_; }
    // Validate every field before changing live state. Persistence encoding is
    // owned by the future arena adapter, never raw struct bytes/padding.
    void restore(const AllRangeState& state);

private:
    unsigned players_;
    AllRangeBounds bounds_;
    AllRangeState state_;
    std::array<ArenaMotion,2> motions_{}; // Last tick presentation paths; never persisted.
    void resolve_motion(unsigned player,std::array<std::int32_t,3> from);
};

} // namespace starfox::simulation
