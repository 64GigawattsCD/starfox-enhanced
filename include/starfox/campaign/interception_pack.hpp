#pragma once
#include "starfox/campaign/pack.hpp"
#include "starfox/simulation/interception_session.hpp"

namespace starfox::campaign {
struct InterceptionPack {
    Pack encounters;
    simulation::InterceptionDefinition strategy;
    std::vector<simulation::InterceptionMission> missions;
};
inline InterceptionPack decode_interception_pack(std::span<const std::uint8_t> bytes) {
    const auto require=[](bool okay){if(!okay)throw std::invalid_argument("Invalid interception scenario pack");};
    constexpr std::string_view magic="SFEINT0";
    require(bytes.size()>=35 && bytes.size()<=1024*1024 && std::equal(magic.begin(),magic.end(),bytes.begin()) && bytes[7]>='1' && bytes[7]<='4');
    std::size_t offset=8;
    const auto word=[&](unsigned count) {
        require(count<=bytes.size()-offset);std::uint32_t result=0;
        for(unsigned i=0;i<count;++i)result|=std::uint32_t(bytes[offset++])<<(8*i);return result;
    };
    const auto point=[&](){return simulation::StrategyPoint{std::bit_cast<std::int32_t>(word(4)),std::bit_cast<std::int32_t>(word(4))};};
    InterceptionPack result;auto& d=result.strategy;
    d.lock_on=bytes[7]=='3';
    if(bytes[7]>='2') {
        for(auto& ship:d.ships){ship=static_cast<simulation::ArenaShip>(word(1));static_cast<void>(simulation::handling(ship));}
        require(bytes[7]>='3' || d.ships!=simulation::ArenaShips{});
    }
    if(bytes[7]=='4') {
        const auto lock=word(1);require(lock<=1);d.lock_on=lock!=0;d.crew.emplace();
        for(auto& name:d.crew->names){const auto size=word(1);require(size>=1 && size<=12);for(unsigned i=0;i<size;++i)name.push_back(static_cast<char>(word(1)));}
        for(auto& ship:d.crew->reserves){ship=static_cast<simulation::ArenaShip>(word(1));static_cast<void>(simulation::handling(ship));}
    }
    d.home=point();d.fleet_start=point();
    d.home_health=static_cast<std::uint16_t>(word(2));d.fleet_speed=static_cast<std::uint16_t>(word(2));d.contact_radius=static_cast<std::uint16_t>(word(2));
    const auto count=word(1);require(count>=1 && count<=64);
    for(unsigned i=0;i<count;++i) {
        simulation::InterceptionThreat threat;threat.id=static_cast<std::uint16_t>(word(2));threat.mission=static_cast<std::uint16_t>(word(2));
        threat.start=point();threat.launch_tick=word(4);threat.speed=static_cast<std::uint16_t>(word(2));threat.damage=static_cast<std::uint16_t>(word(2));d.threats.push_back(threat);
    }
    const auto size=word(4);require(size==bytes.size()-offset);result.encounters=decode(bytes.subspan(offset,size));
    const auto& pack=result.encounters;
    require(pack.ex && pack.route && pack.supports_players(2) && !pack.supports_players(1) && pack.patches.empty() && pack.dialogue.empty());
    require(pack.route->missions.size()<=64);
    for(const auto& mission:pack.route->missions) {
        require(mission.kind==MissionKind::arena_sentry && !mission.lock_on);
        result.missions.push_back({static_cast<std::uint16_t>(result.missions.size()+1),simulation::ArenaTerrain{mission.terrain},mission.interior,mission.boss_program});
    }
    const simulation::InterceptionSession checked(d,result.missions);
    result.strategy=checked.strategy().definition;return result;
}
inline InterceptionPack load_interception_pack(const std::filesystem::path& path) {
    if(std::filesystem::file_size(path)>1024*1024)throw std::invalid_argument("Interception scenario exceeds 1 MiB");
    std::ifstream input(path,std::ios::binary);
    if(!input)throw std::runtime_error("Cannot open interception scenario");
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(input),{}};
    return decode_interception_pack(bytes);
}
}
