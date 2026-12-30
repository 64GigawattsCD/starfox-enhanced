#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace starfox::simulation {
struct ArenaTerrainContact {
    std::array<std::int32_t,3> position{};
    std::int64_t numerator{},denominator{1}; // fraction of the original segment
};
// Authored ground for the default arena. Samples are world-unit elevations;
// queries/returned Y use the simulation's Q8 coordinates (negative Y is up).
// Each cell uses the B-C diagonal: A B / C D. Rendering uses the same triangles.
struct ArenaTerrain {
    static constexpr unsigned side=9;
    static constexpr std::int32_t half_width=4096, spacing=1024, unit=256;
    std::array<std::uint16_t,side*side> elevations{};
    void validate() const;
    [[nodiscard]] bool flat() const noexcept;
    [[nodiscard]] std::int32_t surface_y(std::int32_t x,std::int32_t z) const noexcept;
    // Conservative minimum surface Y along a horizontal segment, after clamping
    // its endpoints to the arena. Includes every crossed grid/diagonal edge and
    // adjacent Q8 samples, so a ridge cannot disappear between endpoint queries.
    [[nodiscard]] std::int32_t highest_surface(std::array<std::int32_t,2> from,
                                             std::array<std::int32_t,2> to) const noexcept;
    // Earliest contact with the continuous triangular surface (border heights
    // extend outside the grid). Bounded shot query: each endpoint coordinate
    // within +/-16512 units and each axis delta <=128 units. Invalid queries throw.
    [[nodiscard]] std::optional<ArenaTerrainContact> shot_contact(
        std::array<std::int32_t,3> from,std::array<std::int32_t,3> to) const;
    bool operator==(const ArenaTerrain&) const = default;
};
}
