#include "starfox/simulation/interception_save.hpp"
#include "starfox/simulation/arena_save.hpp"
#include <algorithm>
#include <bit>
#include <limits>
#include <stdexcept>

namespace starfox::simulation {
namespace {
constexpr std::array<std::uint8_t,8> magic{'S','F','E','I','N','T','C','P'};
void require(bool condition,const char* message) {if(!condition)throw std::invalid_argument(message);}
struct Writer {
    std::vector<std::uint8_t> bytes;
    void word(std::uint64_t value,unsigned width) {for(unsigned i=0;i<width;++i)bytes.push_back(static_cast<std::uint8_t>(value>>(i*8)));}
    void point(StrategyPoint value) {for(auto v:value)word(static_cast<std::uint32_t>(v),4);}
    void block(const std::vector<std::uint8_t>& value) {word(value.size(),4);bytes.insert(bytes.end(),value.begin(),value.end());}
};
struct Reader {
    std::span<const std::uint8_t> bytes;std::size_t offset{};
    std::uint64_t word(unsigned width) {
        require(width<=bytes.size()-offset,"truncated interception save");std::uint64_t value=0;
        for(unsigned i=0;i<width;++i)value|=std::uint64_t(bytes[offset++])<<(i*8);return value;
    }
    std::uint16_t short_word() {return static_cast<std::uint16_t>(word(2));}
    bool flag() {const auto value=word(1);require(value<=1,"invalid interception flag");return value!=0;}
    StrategyPoint point() {StrategyPoint result{};for(auto& v:result)v=std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(word(4)));return result;}
    std::span<const std::uint8_t> block() {
        const auto count=word(4);require(count<=arena_save_limit && count<=bytes.size()-offset,"invalid nested arena size");
        const auto result=bytes.subspan(offset,static_cast<std::size_t>(count));offset+=static_cast<std::size_t>(count);return result;
    }
};
// Detect accidental corruption, not an authentication mechanism.
std::uint64_t checksum(std::span<const std::uint8_t> bytes) {
    std::uint64_t value=14695981039346656037ULL;
    for(auto byte:bytes){value^=byte;value*=1099511628211ULL;}return value;
}
void validate(const InterceptionSessionState& state) {
    require(state.strategy.ticks<=std::numeric_limits<std::uint64_t>::max()-100000,"interception save clock exhausted");
    InterceptionSession checked(state.strategy.definition,state.missions);checked.restore(state);
}
}
std::vector<std::uint8_t> encode_interception_save(const InterceptionSessionState& state,std::uint32_t manifest) {
    validate(state);Writer payload;const auto& s=state.strategy;const auto& d=s.definition;
    const unsigned version=d.crew?4:d.lock_on?3:d.ships==ArenaShips{}?1:2;
    if(version>=2)for(const auto ship:d.ships)payload.word(static_cast<unsigned>(ship),1);
    if(d.crew) {
        payload.word(d.lock_on,1);
        for(const auto& name:d.crew->names){payload.word(name.size(),1);for(const auto c:name)payload.word(static_cast<unsigned char>(c),1);}
        for(const auto ship:d.crew->reserves)payload.word(static_cast<unsigned>(ship),1);
    }
    payload.point(d.home);payload.point(d.fleet_start);
    payload.word(d.home_health,2);payload.word(d.fleet_speed,2);payload.word(d.contact_radius,2);
    payload.word(d.threats.size(),1);
    for(const auto& threat:d.threats) {
        payload.word(threat.id,2);payload.word(threat.mission,2);payload.point(threat.start);
        payload.word(threat.launch_tick,4);payload.word(threat.speed,2);payload.word(threat.damage,2);
    }
    payload.word(state.missions.size(),1);
    for(const auto& mission:state.missions) {
        payload.word(mission.id,2);
        payload.block(encode_arena_save(ArenaCombat(mission.terrain,mission.interior,mission.program).state(),manifest));
    }
    payload.point(s.fleet);payload.word(s.ticks,8);payload.word(s.home_health,2);
    payload.word(s.selected,2);payload.word(s.engaged,2);payload.word(s.retreat_ticks,2);
    payload.word(s.won,1);payload.word(s.lost,1);
    if(d.crew)for(const auto selected:s.reserve_selected)payload.word(selected,1);
    for(const auto& contact:s.contacts){payload.point(contact.position);payload.word(static_cast<unsigned>(contact.status),1);}
    payload.word(state.arena.has_value(),1);
    if(state.arena)payload.block(encode_arena_save(*state.arena,manifest));
    Writer out;out.bytes.assign(magic.begin(),magic.end());out.word(version,4);out.word(version,4);
    out.word(manifest,4);out.word(payload.bytes.size(),4);
    out.bytes.insert(out.bytes.end(),payload.bytes.begin(),payload.bytes.end());
    out.word(checksum(out.bytes),8);require(out.bytes.size()<=interception_save_limit,"interception save too large");return out.bytes;
}
InterceptionSessionState decode_interception_save(std::span<const std::uint8_t> bytes,std::uint32_t manifest) {
    require(bytes.size()>=32 && bytes.size()<=interception_save_limit,"invalid interception save size");
    require(std::equal(magic.begin(),magic.end(),bytes.begin()),"invalid interception save header");
    Reader header{bytes,8};const auto version=header.word(4);require((version>=1 && version<=4) && header.word(4)==version,"unsupported interception version/rules");
    require(header.word(4)==manifest,"interception save asset manifest mismatch");
    require(header.word(4)==bytes.size()-32,"interception payload size mismatch");
    Reader trailer{bytes.last(8)};require(trailer.word(8)==checksum(bytes.first(bytes.size()-8)),"interception checksum mismatch");
    Reader in{bytes.subspan(24,bytes.size()-32)};InterceptionSessionState state;auto& s=state.strategy;auto& d=s.definition;
    d.lock_on=version==3;
    if(version>=2) {
        for(auto& ship:d.ships){ship=static_cast<ArenaShip>(in.word(1));static_cast<void>(handling(ship));}
        require(version>=3 || d.ships!=ArenaShips{},"redundant interception ship save version");
    }
    if(version==4) {
        d.lock_on=in.flag();d.crew.emplace();
        for(auto& name:d.crew->names){const auto size=in.word(1);require(size>=1 && size<=12,"invalid crew name length");for(unsigned i=0;i<size;++i)name.push_back(static_cast<char>(in.word(1)));}
        for(auto& ship:d.crew->reserves){ship=static_cast<ArenaShip>(in.word(1));static_cast<void>(handling(ship));}
    }
    d.home=in.point();d.fleet_start=in.point();d.home_health=in.short_word();d.fleet_speed=in.short_word();d.contact_radius=in.short_word();
    const auto threats=in.word(1);require(threats>=1 && threats<=64,"invalid saved threat count");
    for(unsigned i=0;i<threats;++i) {
        InterceptionThreat threat;threat.id=in.short_word();threat.mission=in.short_word();threat.start=in.point();
        threat.launch_tick=static_cast<std::uint32_t>(in.word(4));threat.speed=in.short_word();threat.damage=in.short_word();d.threats.push_back(threat);
    }
    const auto missions=in.word(1);require(missions>=1 && missions<=64,"invalid saved mission count");
    for(unsigned i=0;i<missions;++i) {
        const auto id=in.short_word();const auto arena=std::get<ArenaCombatState>(decode_arena_save(in.block(),manifest,true));
        require(arena==ArenaCombat(arena.flight.terrain,arena.flight.interior,arena.boss_program).state(),"saved mission definition contains live encounter state");
        state.missions.push_back({id,arena.flight.terrain,arena.flight.interior,arena.boss_program});
    }
    s.fleet=in.point();s.ticks=in.word(8);s.home_health=in.short_word();s.selected=in.short_word();s.engaged=in.short_word();s.retreat_ticks=in.short_word();
    s.won=in.flag();s.lost=in.flag();
    if(d.crew)for(auto& selected:s.reserve_selected)selected=in.flag();
    for(unsigned i=0;i<threats;++i) {
        InterceptionContact contact;contact.position=in.point();contact.status=static_cast<ThreatStatus>(in.word(1));s.contacts.push_back(contact);
    }
    if(in.flag())state.arena=std::get<ArenaCombatState>(decode_arena_save(in.block(),manifest,true));
    require(in.offset==in.bytes.size(),"trailing interception payload");validate(state);return state;
}
}
