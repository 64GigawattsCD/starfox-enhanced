#pragma once
#include "starfox/app/campaign_import.hpp"
#include "starfox/app/atomic_file.hpp"

namespace starfox::app {
inline CampaignImportPlan import_campaign(const std::string& source,const std::filesystem::path& folder,const std::filesystem::path& data_root) {
    struct Input {SDL_IOStream* stream;~Input(){if(stream)SDL_CloseIO(stream);}} input{SDL_IOFromFile(source.c_str(),"rb")};
    if(!input.stream)throw std::runtime_error(std::string("Cannot read selected pack: ")+SDL_GetError());
    std::vector<std::uint8_t> bytes;std::array<std::uint8_t,16384> buffer{};
    for(;;) {
        const auto count=SDL_ReadIO(input.stream,buffer.data(),buffer.size());
        if(bytes.size()+count>1024*1024)throw std::runtime_error("Campaign pack exceeds 1 MiB");
        bytes.insert(bytes.end(),buffer.begin(),buffer.begin()+count);
        // A short successful read is not necessarily EOF (notably SDL file
        // streams and Android document providers). Keep reading until zero.
        if(count==0) {
            if(SDL_GetIOStatus(input.stream)!=SDL_IO_STATUS_EOF)throw std::runtime_error("Selected pack could not be read completely");
            break;
        }
    }
    const auto plan=plan_campaign_import(bytes,folder,data_root);
    if(plan.already_installed)return plan;
    AtomicFile file{plan.destination};
    if(!file.write({reinterpret_cast<const char*>(bytes.data()),bytes.size()})
        || std::filesystem::exists(plan.destination) || !file.commit())throw std::runtime_error("Could not install campaign pack; existing files preserved");
    return plan;
}
}
