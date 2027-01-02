#pragma once
#include "starfox/app/campaign_library.hpp"
#include "starfox/audio/speech_cache.hpp"

namespace starfox::app {
struct CampaignImportPlan {std::filesystem::path destination;bool already_installed{};bool speech{};};
inline bool is_speech_import(std::span<const std::uint8_t> bytes) {
    constexpr std::string_view magic="SFEVOICE1";
    return bytes.size()>=magic.size() && std::equal(magic.begin(),magic.end(),bytes.begin());
}
inline CampaignImportPlan plan_speech_import(std::span<const std::uint8_t> bytes,
    const std::filesystem::path& folder,const std::filesystem::path& data_root) {
    const auto cache=audio::decode_speech_cache(bytes);
    const auto catalog=scan_campaigns(folder,data_root);
    if(!catalog.notice.empty())throw std::runtime_error(catalog.notice);
    for(const auto& entry:catalog.entries) {
        if(!entry.pack || entry.pack->id!=cache.identity.campaign || entry.pack->revision!=cache.identity.revision)continue;
        if(!entry.error.empty())throw std::runtime_error(entry.error);
        const auto& pack=*entry.pack;
        if(entry.interception || pack.dialogue.empty() || pack.manifest!=cache.identity.manifest || pack.base_crc!=cache.identity.base_crc)
            throw std::runtime_error("Speech cache does not match this campaign's dialogue or assets");
        for(const auto& clip:cache.clips)
            if(std::none_of(pack.dialogue.begin(),pack.dialogue.end(),[&](const auto& line){return line.id==clip.id;}))
                throw std::runtime_error("Speech cache contains a dialogue ID absent from this campaign");
        auto destination=entry.file;destination.replace_extension(".sfevoice");
        if(std::filesystem::exists(destination)) {
            if(std::filesystem::is_regular_file(destination) && std::filesystem::file_size(destination)==bytes.size()) {
                std::ifstream input(destination,std::ios::binary);
                const std::vector<std::uint8_t> existing{std::istreambuf_iterator<char>(input),{}};
                if(!input.bad() && std::equal(existing.begin(),existing.end(),bytes.begin(),bytes.end()))return {destination,true,true};
            }
            throw std::runtime_error("A different speech cache is already installed; existing file preserved");
        }
        return {destination,false,true};
    }
    throw std::runtime_error("Import the matching campaign revision before its speech cache");
}
inline CampaignImportPlan plan_campaign_import(std::span<const std::uint8_t> bytes,
    const std::filesystem::path& folder,const std::filesystem::path& data_root) {
    if(is_speech_import(bytes))return plan_speech_import(bytes,folder,data_root);
    const bool strategic=bytes.size()>=7 && std::equal(bytes.begin(),bytes.begin()+7,"SFEINT0");
    const auto pack=strategic?campaign::decode_interception_pack(bytes).encounters:campaign::decode(bytes);
    const auto catalog=scan_campaigns(folder,data_root);
    if(!catalog.notice.empty())throw std::runtime_error(catalog.notice);
    for(const auto& entry:catalog.entries)if(entry.pack && entry.pack->id==pack.id && entry.pack->revision==pack.revision) {
        if(!entry.error.empty())throw std::runtime_error(entry.error);
        if(entry.interception==strategic && std::filesystem::file_size(entry.file)==bytes.size()) {
            std::ifstream input(entry.file,std::ios::binary);
            const std::vector<std::uint8_t> existing{std::istreambuf_iterator<char>(input),{}};
            if(!input.bad() && std::equal(existing.begin(),existing.end(),bytes.begin(),bytes.end()))return {entry.file,true};
        }
        throw std::runtime_error("This campaign revision is already installed with different content. Export a new revision to preserve progress.");
    }
    if(catalog.entries.size()>=258)throw std::runtime_error("The library already contains 256 packs");
    const auto destination=folder/((strategic?"interception-":"pack-")+pack.id+"-revision-"+std::to_string(pack.revision)+(strategic?".sfei":".sfcp"));
    if(std::filesystem::exists(destination))throw std::runtime_error("The import filename is already occupied; existing file preserved");
    return {destination,false};
}
}
