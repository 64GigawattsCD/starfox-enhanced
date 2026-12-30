#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>
namespace starfox::simulation {
struct ArenaTerrain;
struct ArenaInterior;
// Shared authoring/runtime contract for the fixed two-player sentry encounter.
void validate_arena_sentry_layout(const ArenaInterior&,const ArenaTerrain&);
// Authored axis-aligned solids in world units; negative Y is up. IDs remain
// stable when editor storage order changes. Runtime queries use Q8 units.
struct ArenaSolid {
    std::uint32_t id{};
    std::array<std::int32_t,3> minimum{},maximum{};
    bool operator==(const ArenaSolid&) const = default;
};
enum class ArenaContactMode { touch, enter };
struct ArenaSolidContact {
    std::uint32_t id{};
    std::array<std::int32_t,3> position{};
    std::array<std::int8_t,3> normal{}; // outward axis signs; corners may have several
    std::int64_t numerator{},denominator{1};
    bool starts_inside{};
    bool operator==(const ArenaSolidContact&) const = default;
};
struct ArenaMotion {
    std::array<std::int32_t,3> position{};
    std::array<bool,3> blocked{};
    // Contact waypoints followed by the final position. The starting position
    // is supplied by the caller. At most three blocked axes plus one endpoint.
    std::array<std::array<std::int32_t,3>,4> path{};
    unsigned path_size{};
    bool precision_stop{}; // no adjacent Q8 contact point had a clear approach
    bool operator==(const ArenaMotion&) const = default;
};
struct ArenaInterior {
    static constexpr unsigned capacity=32;
    std::vector<ArenaSolid> solids;
    void validate() const;
    // Earliest swept point/box contact. half_extent expands each solid by the
    // moving body's Q8 half dimensions (0..128 world units per axis).
    // touch includes grazing and endpoint contact (shots/occlusion); enter
    // requires penetration, allowing movement away from or along a wall.
    // Endpoints must lie within +/-16512 world units. Ties use stable solid ID.
    // Fractions are exact; non-contact axes round Q8 travel toward the start.
    [[nodiscard]] std::optional<ArenaSolidContact> sweep(
        std::array<std::int32_t,3> from,std::array<std::int32_t,3> to,
        std::array<std::int32_t,3> half_extent={},
        ArenaContactMode mode=ArenaContactMode::touch) const;
    // Sweep and slide a body toward a desired endpoint. Each collision removes
    // only motion into its contact axes. Starts embedded in a solid are errors;
    // this API never silently relocates a restored/spawned body.
    [[nodiscard]] ArenaMotion move(std::array<std::int32_t,3> from,
        std::array<std::int32_t,3> to,std::array<std::int32_t,3> half_extent={}) const;
    bool operator==(const ArenaInterior&) const = default;
};
}
