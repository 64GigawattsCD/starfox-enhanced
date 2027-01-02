#pragma once

#include "starfox/assets/bps.hpp"
#include "starfox/campaign/route.hpp"
#include <optional>
#include <bit>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace starfox::campaign {
struct Patch {
    std::uint32_t offset{};
    std::vector<std::uint8_t> expected, replacement;
};
struct Dialogue {
    std::uint32_t offset{};
    std::string id;
};
struct Pack {
    std::uint32_t manifest{}, base_crc{}, base_size{}, revision{};
    bool ex{}, declared_players{};
    std::uint32_t player_counts{1};
    [[nodiscard]] bool supports_players(unsigned count) const noexcept {
        return count>=1 && count<=2 && (player_counts & (1U<<(count-1U)))!=0;
    }
    std::string id, title, start_symbol;
    std::vector<Patch> patches;
    std::vector<Dialogue> dialogue;
    std::optional<Route> route;
    std::vector<std::string> mission_briefings; // Presentation only, indexed by route mission.
};

inline Pack decode(std::span<const std::uint8_t> data) {
    const auto fail = [] { throw std::runtime_error("Invalid or unsupported campaign pack"); };
    if (data.size() < 48 || data.size() > 1024*1024) fail();
    constexpr std::string_view magic = "SFECPK";
    if (!std::equal(magic.begin(), magic.end(), data.begin())
        || data[6]<'0' || data[6]>'9' || data[7]<'0' || data[7]>'9') fail();
    const unsigned version=(data[6]-'0')*10+data[7]-'0';
    if(version<1 || version>18)fail();
    if(version==17 || version==18) {
        std::size_t at=8;const auto end=data.size()-4;
        const auto read=[&]() {if(at>end || end-at<4)fail();std::uint32_t n{};for(unsigned i=0;i<4;++i)n|=std::uint32_t(data[at++])<<(8*i);return n;};
        std::uint32_t checksum{};for(unsigned i=0;i<4;++i)checksum|=std::uint32_t(data[end+i])<<(8*i);
        if(assets::crc32(data.first(end))!=checksum)fail();
        const auto size=read();if(size<48 || size>end-at)fail();
        const auto base=data.subspan(at,size);at+=size;
        if(base[6]>'1' || (base[6]=='1' && base[7]>'6'))fail();
        auto pack=decode(base);if(!pack.route || !pack.ex)fail();
        if(read()!=pack.route->missions.size())fail();bool any=false;
        for(auto& mission:pack.route->missions) {
            const auto count=read();if(count>simulation::DockableVehicles::capacity)fail();any|=count!=0;
            for(unsigned i=0;i<count;++i) {
                simulation::DockSite site;site.body.id=read();site.body.kind=simulation::DockBodyKind::mech;
                if(version==18){const auto kind=read();if(kind>1)fail();site.body.kind=kind?simulation::DockBodyKind::tank:simulation::DockBodyKind::mech;}
                const auto hp=read();if(!hp || hp>10000)fail();site.body.maximum_health=static_cast<std::uint16_t>(hp);
                for(auto* point:{&site.position,&site.half_extent,&site.socket_offset,&site.egress_offset})for(auto& v:*point)v=std::bit_cast<std::int32_t>(read());
                site.capture_half_extent=std::bit_cast<std::int32_t>(read());
                if(!mission.mechs.empty() && site.body.id<=mission.mechs.back().body.id)fail();mission.mechs.push_back(site);
            }
            if(version==18){const auto present=read();if(present>1)fail();if(present){
                mission.ground_entry.emplace();for(auto& point:*mission.ground_entry)for(auto& v:point)v=std::bit_cast<std::int32_t>(read());
            }}
        }
        if(at!=end || !any)fail();pack.route->validate();pack.route->identity=checksum;return pack;
    }
    if(version==15 || version==16) {
        std::size_t at=8;const auto end=data.size()-4;
        const auto read=[&]() {if(at>end || end-at<4)fail();std::uint32_t n{};for(unsigned i=0;i<4;++i)n|=std::uint32_t(data[at++])<<(8*i);return n;};
        std::uint32_t checksum{};for(unsigned i=0;i<4;++i)checksum|=std::uint32_t(data[end+i])<<(8*i);
        if(assets::crc32(data.first(end))!=checksum)fail();
        const auto size=read();if(size<48 || size>end-at)fail();
        const auto base=data.subspan(at,size);at+=size;
        if(base[6]>'1' || (base[6]=='1' && base[7]>'4'))fail();
        auto pack=decode(base);if(!pack.route || !pack.ex)fail();
        const auto count=read();if(count!=pack.route->missions.size())fail();
        bool any=false;
        for(auto& mission:pack.route->missions) {
            const auto present=read();if(present>1)fail();if(!present)continue;any=true;
            FlightGates gates;gates.origin_cursor=read();const auto wait=read(),step=read(),total=read();
            if(wait>32767 || step>32767 || !total || total>64)fail();
            gates.origin_wait=static_cast<std::uint16_t>(wait);gates.maximum_step=static_cast<std::uint16_t>(step);
            for(unsigned n=0;n<total;++n) {
                simulation::FlightGate gate;gate.distance=read();
                gate.x=std::bit_cast<std::int32_t>(read());gate.y=std::bit_cast<std::int32_t>(read());
                gate.half_width=std::bit_cast<std::int32_t>(read());gate.half_height=std::bit_cast<std::int32_t>(read());
                gates.gates.push_back(gate);
            }
            if(version==16) {
                const auto outcome=read();if(outcome>16)fail();
                gates.completion_exit=static_cast<std::uint8_t>(outcome);
            }
            mission.flight_gates=std::move(gates);
        }
        if(at!=end || !any)fail();pack.route->validate();pack.route->identity=checksum;return pack;
    }
    if(version==14) {
        std::size_t at=8;const auto end=data.size()-4;
        const auto read=[&]() {if(at>end || end-at<4)fail();std::uint32_t n{};for(unsigned i=0;i<4;++i)n|=std::uint32_t(data[at++])<<(8*i);return n;};
        std::uint32_t checksum{};for(unsigned i=0;i<4;++i)checksum|=std::uint32_t(data[end+i])<<(8*i);
        if(assets::crc32(data.first(end))!=checksum)fail();
        const auto size=read();if(size<48 || size>end-at)fail();
        const auto base=data.subspan(at,size);at+=size;
        // Never permit nested envelopes, even when their checksums are valid.
        if(base[6]>'1' || (base[6]=='1' && base[7]>'3'))fail();
        auto pack=decode(base);if(!pack.route)fail();
        const auto count=read();if(count!=pack.route->missions.size())fail();
        bool any=false;
        for(unsigned i=0;i<count;++i) {
            const auto length=read();if(length>320 || length>end-at)fail();
            const auto bytes=data.subspan(at,length);at+=length;
            if(!std::all_of(bytes.begin(),bytes.end(),[](unsigned char c){return (c>=32 && c<=126) || c=='\n';}))fail();
            const bool visible=std::any_of(bytes.begin(),bytes.end(),[](unsigned char c){return c>32;});
            if(length && !visible)fail();any|=visible;
            pack.mission_briefings.emplace_back(bytes.begin(),bytes.end());
        }
        if(at!=end || !any)fail();
        pack.route->identity=checksum;
        return pack;
    }
    const bool version2=version>=2;
    const bool version3=version==3;
    const bool version4=version>=4;
    const bool version5=version>=5;
    const bool version6=version==6;
    const bool version7=version>=7;
    const bool version8=version>=8;
    const bool version9=version>=9;
    const bool version10=version>=10;
    const bool version11=version>=11;
    const bool version12=version>=12;
    const bool version13=version==13;
    std::size_t cursor = 8;
    const auto u32 = [&]() {
        if (cursor > data.size()-4 || data.size()-4-cursor < 4) fail();
        std::uint32_t result{};
        for (unsigned i=0;i<4;++i) result |= std::uint32_t(data[cursor++]) << (i*8);
        return result;
    };
    std::uint32_t checksum{};
    for (unsigned i=0;i<4;++i) checksum |= std::uint32_t(data[data.size()-4+i]) << (i*8);
    if (assets::crc32(data.first(data.size()-4)) != checksum) fail();
    const auto bytes = [&](std::size_t count) {
        if (cursor > data.size()-4 || count > data.size()-4-cursor) fail();
        auto value = data.subspan(cursor,count);
        cursor += count;
        return value;
    };
    const auto text = [&](std::size_t maximum,bool allow_empty=false) {
        const auto count=u32();
        if ((!count && !allow_empty) || count>maximum) fail();
        const auto value=bytes(count);
        if (std::find(value.begin(),value.end(),0)!=value.end()) fail();
        return std::string(value.begin(),value.end());
    };
    Pack pack;
    pack.manifest=u32();pack.base_crc=u32();pack.base_size=u32();
    const auto experience=u32();
    if (experience>1 || !pack.base_size || pack.base_size>4*1024*1024) fail();
    pack.ex=experience==1; pack.revision=u32();
    if (!pack.revision) fail();
    pack.declared_players=version4;
    pack.player_counts=version4?u32():(pack.ex?3U:1U);
    if(!pack.player_counts || pack.player_counts>3U || (!pack.ex && pack.player_counts!=1U)) fail();
    pack.id=text(64);pack.title=text(640);pack.start_symbol=text(128);
    const auto lower=[](char c) {return c>='a' && c<='z';};
    const auto upper=[](char c) {return c>='A' && c<='Z';};
    const auto digit=[](char c) {return c>='0' && c<='9';};
    if (!lower(pack.id.front()) || !std::all_of(pack.id.begin(),pack.id.end(),[&](char c) {
            return lower(c)||digit(c)||c=='_'||c=='-';})) fail();
    if (!(lower(pack.start_symbol.front())||upper(pack.start_symbol.front())||pack.start_symbol.front()=='_')
        || !std::all_of(pack.start_symbol.begin(),pack.start_symbol.end(),[&](char c) {
            return lower(c)||upper(c)||digit(c)||c=='_';})) fail();
    const auto count=u32();
    if (count>65536) fail();
    std::uint32_t previous_end{};
    for (std::uint32_t index=0;index<count;++index) {
        Patch patch;
        patch.offset=u32();
        const auto size=u32();
        if (!size || patch.offset<previous_end || patch.offset>pack.base_size
            || size>pack.base_size-patch.offset) fail();
        const auto expected=bytes(size), replacement=bytes(size);
        patch.expected.assign(expected.begin(),expected.end());
        patch.replacement.assign(replacement.begin(),replacement.end());
        previous_end=patch.offset+size;
        pack.patches.push_back(std::move(patch));
    }
    if(version2) {
        const auto lines=u32();
        if((!lines && !version3 && !version4) || lines>256) fail();
        for(std::uint32_t index=0;index<lines;++index) {
            Dialogue line;line.offset=u32();line.id=text(64);
            if(line.offset>=pack.base_size || !lower(line.id.front())
                || !std::all_of(line.id.begin(),line.id.end(),[&](char c) {
                    return lower(c)||digit(c)||c=='_'||c=='-';})) fail();
            if(std::any_of(pack.dialogue.begin(),pack.dialogue.end(),[&](const Dialogue& old) {
                return old.offset==line.offset || old.id==line.id;})) fail();
            pack.dialogue.push_back(std::move(line));
        }
    }
    const auto has_route=version4?u32():(version3?1U:0U);
    if(has_route>1U || (has_route && !pack.ex)) fail();
    if(has_route) {
        Route route;route.identity=checksum;route.entry=u32();
        const auto count=u32();if(!count || count>256) fail();
        for(std::uint32_t i=0;i<count;++i) {
            Mission m;m.id=text(64);
            if(version7) {const auto kind=u32();if(kind>1) fail();m.kind=static_cast<MissionKind>(kind);}
            if(version8) {
                const auto count=u32();if(count!=0 && count!=81) fail();
                if(count && m.kind!=MissionKind::arena_sentry) fail();
                for(unsigned j=0;j<count;++j) {const auto h=u32();if(h>512) fail();m.terrain[j]=static_cast<std::uint16_t>(h);}
            }
            if(version9) {
                const auto count=u32();if(count>simulation::ArenaInterior::capacity)fail();
                for(unsigned j=0;j<count;++j) {
                    simulation::ArenaSolid solid;solid.id=u32();
                    for(auto& value:solid.minimum)value=std::bit_cast<std::int32_t>(u32());
                    for(auto& value:solid.maximum)value=std::bit_cast<std::int32_t>(u32());
                    if(!m.interior.solids.empty() && solid.id<=m.interior.solids.back().id)fail();
                    m.interior.solids.push_back(solid);
                }
            }
            if(version10) {
                const auto count=u32();if(count>8)fail();
                if(count) {
                    m.boss_program.emplace();
                    const auto bounded=[&](unsigned maximum){const auto value=u32();if(value>maximum)fail();return value;};
                    for(unsigned j=0;j<count;++j) {
                        simulation::ArenaBossPhase p;
                        p.id=static_cast<std::uint16_t>(bounded(65535));
                        p.health=static_cast<std::uint16_t>(bounded(4096));
                        p.windup=static_cast<std::uint16_t>(bounded(120));
                        p.recovery=static_cast<std::uint16_t>(bounded(120));
                        p.speed=static_cast<std::uint16_t>(bounded(128));
                        p.spread=static_cast<std::uint16_t>(bounded(512));
                        p.shots=static_cast<std::uint8_t>(bounded(5));
                        p.recovery_only=bounded(1)!=0;
                        m.boss_program->phases.push_back(p);
                    }
                }
            }
            if(version11) {
                const auto extent=u32(),period=u32();
                if(extent || period) {
                    if(!m.boss_program || extent>512 || period>1024)fail();
                    m.boss_program->patrol=simulation::ArenaBossPatrol{static_cast<std::uint16_t>(extent),static_cast<std::uint16_t>(period)};
                }
            }
            if(version12) {
                const auto count=u32();if(count>4 || (count && !m.boss_program))fail();
                for(unsigned i=0;i<count;++i) {
                    const auto id=u32(),health=u32(),radius=u32();
                    if(id>65535 || health>1024 || radius>96)fail();
                    simulation::ArenaBossWeakPoint part{static_cast<std::uint16_t>(id),static_cast<std::uint16_t>(health),static_cast<std::uint16_t>(radius)};
                    for(auto& v:part.offset) {
                        const auto value=std::bit_cast<std::int32_t>(u32());if(value<-512 || value>512)fail();
                        v=static_cast<std::int16_t>(value);
                    }
                    m.boss_program->weak_points.push_back(part);
                }
            }
            if(version13){const auto lock=u32();if(lock>1)fail();m.lock_on=lock!=0;}
            m.start_symbol=text(128,m.kind==MissionKind::arena_sentry);
            if(m.kind==MissionKind::native && (!(lower(m.start_symbol[0])||upper(m.start_symbol[0])||m.start_symbol[0]=='_')
                || !std::all_of(m.start_symbol.begin(),m.start_symbol.end(),[&](char c) {
                    return lower(c)||upper(c)||digit(c)||c=='_';}))) fail();
            const auto exits=u32();if(!exits || exits>16) fail();
            for(std::uint32_t j=0;j<exits;++j) {Exit e;e.name=text(64);e.target=u32();m.exits.push_back(std::move(e));}
            route.missions.push_back(std::move(m));
        }
        route.validate();
        const auto& first=route.missions[route.entry];
        if((first.kind==MissionKind::native?first.start_symbol:std::string{"LEVEL1_1"})!=pack.start_symbol) fail();
        if(version7 && (!route.has_arena() || pack.player_counts!=2)) fail();
        if(version8 && !version9 && !route.has_terrain()) fail();
        if(version9 && !version10 && !route.has_interior())fail();
        if(version10 && !version13 && !route.has_boss_program())fail();
        if(version11 && !version12 && !std::any_of(route.missions.begin(),route.missions.end(),[](const auto& m){return m.boss_program && m.boss_program->patrol;}))fail();
        if(version12 && !version13 && !std::any_of(route.missions.begin(),route.missions.end(),[](const auto& m){return m.boss_program && !m.boss_program->weak_points.empty();}))fail();
        if(version13 && !route.has_lock_on())fail();
        pack.route=std::move(route);
    }
    if(version5) {
        const auto features=u32();
        if(version13) {
            if(!pack.route || !(features&32) || features>63 || ((features&2) && !(features&1))
                || bool(features&4)!=pack.route->has_terrain() || bool(features&8)!=pack.route->has_interior()
                || bool(features&16)!=pack.route->has_boss_program())fail();
        } else if(version10) {
            if(!pack.route || !(features&16) || features>31 || ((features&2) && !(features&1))
                || bool(features&4)!=pack.route->has_terrain()
                || bool(features&8)!=pack.route->has_interior())fail();
        } else if(version9) {
            if(!pack.route || !(features&8) || features>15 || ((features&2) && !(features&1))
                || bool(features&4)!=pack.route->has_terrain())fail();
        } else if(!pack.route || (version8?(features!=4 && features!=5 && features!=7):version7?(features!=0 && features!=1 && features!=3):features!=(version6?3U:1U))) fail();
        pack.route->authored_boss_meter=(features&1)!=0;
        pack.route->authored_component_meter=(features&2)!=0;
    }
    if (cursor!=data.size()-4) fail();
    return pack;
}

inline Pack load(const std::filesystem::path& path) {
    const auto size=std::filesystem::file_size(path);
    if (size>1024*1024) throw std::runtime_error("Campaign pack exceeds 1 MiB");
    std::ifstream input(path,std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open campaign pack");
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(input),{}};
    return decode(bytes);
}

inline void apply(const Pack& pack,std::vector<std::uint8_t>& image,std::uint32_t manifest) {
    if (manifest!=pack.manifest || image.size()!=pack.base_size || assets::crc32(image)!=pack.base_crc)
        throw std::runtime_error("Campaign base assets do not match this pack");
    // Check every patch before changing anything, even for directly constructed Packs.
    std::size_t previous_end{};
    for (const auto& patch:pack.patches) {
        if (patch.expected.empty() || patch.expected.size()!=patch.replacement.size()
            || patch.offset<previous_end || patch.offset>image.size()
            || patch.expected.size()>image.size()-patch.offset
            || !std::equal(patch.expected.begin(),patch.expected.end(),image.begin()+patch.offset))
            throw std::runtime_error("Campaign patch source does not match or overlaps");
        previous_end=patch.offset+patch.expected.size();
    }
    for (const auto& patch:pack.patches)
        std::copy(patch.replacement.begin(),patch.replacement.end(),image.begin()+patch.offset);
}
} // namespace starfox::campaign
