#pragma once
#include "starfox/simulation/arena_combat.hpp"
#include <cstddef>
#include <span>
#include <variant>
#include <vector>

namespace starfox::simulation {
using ArenaSavedState = std::variant<AllRangeState,ArenaCombatState>;
// Explicit little-endian format, not struct bytes. Version/rules/content/mode
// and all simulation fields are checked before returning a replacement state.
inline constexpr std::size_t arena_save_limit=32768;
std::vector<std::uint8_t> encode_arena_save(const ArenaSavedState&,std::uint32_t manifest);
ArenaSavedState decode_arena_save(std::span<const std::uint8_t>,std::uint32_t manifest,bool boss);
} // namespace starfox::simulation
