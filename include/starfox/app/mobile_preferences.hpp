#pragma once
#include "starfox/app/mobile_storage.hpp"
#include "starfox/app/atomic_file.hpp"
#include <fstream>
#include <vector>

namespace starfox::app {
// Seed device-facing preferences once. Never import gameplay state or replace
// settings the player already changed for this campaign.
inline void seed_mobile_campaign_preferences(const std::filesystem::path& root,
    const std::filesystem::path& requested) {
    const auto destination=mobile_data_directory(root,requested);
    if(destination==mobile_data_directory(root,root))return;
    for(const auto* name:{"pregame.cfg","input-bindings.cfg","hud-layout.cfg","touch-layout.cfg"}) {
        const auto target=mobile_data_directory(root,destination/name);
        if(std::filesystem::exists(target))continue;
        const auto source=mobile_data_directory(root,root/name);
        if(!std::filesystem::is_regular_file(source))continue;
        constexpr std::size_t limit=1024*1024;
        if(std::filesystem::file_size(source)>limit)throw std::runtime_error("Device preference file exceeds 1 MiB");
        std::ifstream input(source,std::ios::binary);
        if(!input)throw std::runtime_error("Cannot read device preferences");
        std::vector<char> bytes(limit+1);input.read(bytes.data(),bytes.size());
        const auto count=static_cast<std::size_t>(input.gcount());
        if(input.bad() || count>limit)throw std::runtime_error("Cannot read complete device preferences");
        AtomicFile output{target};
        if(!output.write({bytes.data(),count}))throw std::runtime_error("Cannot stage campaign preferences");
        if(std::filesystem::exists(target))continue;
        if(!output.commit())throw std::runtime_error("Cannot install campaign preferences");
    }
}
}
