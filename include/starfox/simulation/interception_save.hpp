#pragma once
#include "starfox/simulation/interception_session.hpp"
#include <span>

namespace starfox::simulation {
inline constexpr std::size_t interception_save_limit=1024*1024;
// Versioned, bounded little-endian checkpoint. Existing arena encodings remain
// unchanged and are nested for mission definitions and the active encounter.
std::vector<std::uint8_t> encode_interception_save(const InterceptionSessionState&,std::uint32_t manifest);
InterceptionSessionState decode_interception_save(std::span<const std::uint8_t>,std::uint32_t manifest);
}
