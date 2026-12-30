#pragma once

#include "starfox/input/input_latch.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <istream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace starfox::input {
using CoopReplay = std::vector<std::array<ButtonMask, 2>>;

// Development recordings contain only tick-indexed button masks. Bind them to
// the stage and companion manifest; no game assets or state mutations are stored.
inline CoopReplay read_coop_replay(std::istream& input, std::string_view map,
    std::uint32_t manifest) {
    std::string magic, recorded_map;
    std::uint32_t recorded_manifest{};
    if (!(input >> magic >> recorded_map >> recorded_manifest)
        || magic != "SFE_COOP_INPUT_V1" || recorded_map != map || recorded_manifest != manifest)
        throw std::runtime_error("Replay header does not match this stage and asset bundle");
    CoopReplay result;
    std::size_t tick{};
    for (;;) {
        input >> std::ws;
        if (input.eof()) break;
        unsigned p1{}, p2{};
        if (!(input >> tick >> p1 >> p2) || tick != result.size() || p1 > 65535 || p2 > 65535
            || result.size() >= 100000)
            throw std::runtime_error("Malformed, oversized or non-sequential replay input");
        result.push_back({static_cast<ButtonMask>(p1), static_cast<ButtonMask>(p2)});
    }
    if (!input.eof() || result.empty()) throw std::runtime_error("Empty or malformed replay");
    return result;
}

inline CoopReplay load_coop_replay(const std::filesystem::path& path,
    std::string_view map, std::uint32_t manifest) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Cannot open co-op replay");
    return read_coop_replay(input, map, manifest);
}
} // namespace starfox::input
