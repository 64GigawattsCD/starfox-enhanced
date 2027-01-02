#include "starfox/simulation/arena_save.hpp"
#include <algorithm>
#include <bit>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace starfox::simulation {
namespace {
constexpr std::array<std::uint8_t,8> magic{'S','F','E','A','R','E','N','A'};
// Version/rules 1 remain byte-identical for flight-only states. Version/rules 2
// add vehicle mode and transform-edge history. Version/rules 3 additionally
// store the terrain grid. Version 4 adds bounded interior solids. Empty
// interiors retain the historical canonical version-1/2/3 encodings.
struct Writer {
    std::vector<std::uint8_t> bytes;
    void word(std::uint64_t value,unsigned width) {
        for(unsigned i=0;i<width;++i) bytes.push_back(static_cast<std::uint8_t>(value>>(i*8)));
    }
};
struct Reader {
    std::span<const std::uint8_t> bytes;
    std::size_t offset{};
    std::uint64_t word(unsigned width) {
        if(width>bytes.size()-offset) throw std::invalid_argument("truncated arena save");
        std::uint64_t value{};
        for(unsigned i=0;i<width;++i) value|=std::uint64_t{bytes[offset++]}<<(i*8);
        return value;
    }
    std::int32_t signed32() {return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(word(4)));}
    std::int16_t signed16() {return std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(word(2)));}
    bool flag() {const auto value=word(1);if(value>1) throw std::invalid_argument("invalid arena save flag");return value!=0;}
};
// Accidental-corruption detection only; saves are not authenticated.
std::uint64_t checksum(std::span<const std::uint8_t> bytes) {
    std::uint64_t value=14695981039346656037ULL;
    for(auto byte:bytes) {value^=byte;value*=1099511628211ULL;}
    return value;
}
void validate(const ArenaSavedState& state) {
    const auto ticks=std::visit([](const auto& value) -> std::uint64_t {
        if constexpr(std::is_same_v<std::decay_t<decltype(value)>,AllRangeState>) return value.ticks;
        else return value.flight.ticks;
    },state);
    if(ticks>std::numeric_limits<std::uint64_t>::max()-100000)
        throw std::invalid_argument("arena save tick counter exhausted");
    if(const auto* combat=std::get_if<ArenaCombatState>(&state)) ArenaCombat{}.restore(*combat);
    else AllRangeFlight{}.restore(std::get<AllRangeState>(state));
}
void write_flight(Writer& out,const AllRangeState& state) {
    out.word(state.ticks,8);
    for(const auto& pilot:state.pilots) {
        for(auto value:pilot.position) out.word(static_cast<std::uint32_t>(value),4);
        out.word(pilot.yaw,2);out.word(static_cast<std::uint16_t>(pilot.pitch),2);
        out.word(static_cast<std::uint16_t>(pilot.bank),2);out.word(static_cast<std::uint32_t>(pilot.speed),4);
        out.word(pilot.boost_energy,1);out.word(pilot.active,1);
    }
}
AllRangeState read_flight(Reader& in) {
    AllRangeState state;state.ticks=in.word(8);
    for(auto& pilot:state.pilots) {
        for(auto& value:pilot.position) value=in.signed32();
        pilot.yaw=static_cast<std::uint16_t>(in.word(2));pilot.pitch=in.signed16();pilot.bank=in.signed16();
        pilot.speed=in.signed32();pilot.boost_energy=static_cast<std::uint8_t>(in.word(1));pilot.active=in.flag();
    }
    return state;
}
}
std::vector<std::uint8_t> encode_arena_save(const ArenaSavedState& state,std::uint32_t manifest) {
    validate(state);
    if(const auto* combat=std::get_if<ArenaCombatState>(&state);combat && combat->mechs) {
        auto base=*combat;base.mechs.reset();const auto legacy=encode_arena_save(base,manifest);
        Writer payload;payload.word(legacy.size(),4);payload.bytes.insert(payload.bytes.end(),legacy.begin(),legacy.end());
        const auto& mechs=*combat->mechs;payload.word(mechs.sites.size(),1);
        for(const auto& site:mechs.sites) {
            payload.word(site.body.id,4);payload.word(static_cast<unsigned>(site.body.kind),1);payload.word(site.body.maximum_health,2);
            for(const auto point:{site.position,site.half_extent,site.socket_offset,site.egress_offset})for(auto v:point)payload.word(static_cast<std::uint32_t>(v),4);
            payload.word(site.capture_half_extent,4);
        }
        for(const auto& point:mechs.spawn)for(auto v:point)payload.word(static_cast<std::uint32_t>(v),4);
        payload.word(mechs.controller.size(),4);payload.bytes.insert(payload.bytes.end(),mechs.controller.begin(),mechs.controller.end());
        const unsigned version=std::any_of(mechs.sites.begin(),mechs.sites.end(),[](const auto& s){return s.body.kind==DockBodyKind::tank;})?11:10;
        Writer out;out.bytes.assign(magic.begin(),magic.end());out.word(version,2);out.word(1,2);out.word(version,4);out.word(manifest,4);out.word(payload.bytes.size(),4);
        out.bytes.insert(out.bytes.end(),payload.bytes.begin(),payload.bytes.end());out.word(checksum(out.bytes),8);
        if(out.bytes.size()>arena_save_limit)throw std::length_error("mech arena save exceeds bound");
        return out.bytes;
    }
    Writer payload;
    const auto* combat=std::get_if<ArenaCombatState>(&state);
    const bool lock_on=combat && combat->lock_on;
    const auto& flight=combat?combat->flight:std::get<AllRangeState>(state);
    const bool ships=std::any_of(flight.pilots.begin(),flight.pilots.end(),[](const auto& p){return p.ship!=ArenaShip::balanced;});
    const bool program=combat && combat->boss_program.has_value();
    const bool parts=program && !combat->boss_program->weak_points.empty();
    const bool patrol=program && combat->boss_program->patrol.has_value();
    const bool interior=!flight.interior.solids.empty();
    const bool terrain=program || interior || !flight.terrain.flat();
    const bool vehicles=terrain || std::any_of(flight.pilots.begin(),flight.pilots.end(),[](const auto& p) {
        return p.vehicle!=ArenaVehicle::flight || p.transform_held;
    });
    write_flight(payload,flight);
    if(vehicles) for(const auto& pilot:flight.pilots) {
        payload.word(static_cast<unsigned>(pilot.vehicle),1);payload.word(pilot.transform_held,1);
    }
    if(terrain) for(auto height:flight.terrain.elevations) payload.word(height,2);
    if(interior || program) {
        auto solids=flight.interior.solids;
        std::sort(solids.begin(),solids.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        payload.word(solids.size(),1);
        for(const auto& solid:solids) {
            payload.word(solid.id,2);
            for(auto value:solid.minimum)payload.word(static_cast<std::uint16_t>(value),2);
            for(auto value:solid.maximum)payload.word(static_cast<std::uint16_t>(value),2);
        }
    }
    if(combat) {
        for(unsigned p=0;p<2;++p) {
            payload.word(combat->health[p],2);payload.word(combat->invulnerability[p],2);
            payload.word(combat->respawn[p],2);payload.word(combat->fire_delay[p],2);
            payload.word(combat->reserves[p],1);payload.word(combat->damage_dealt[p],4);
            payload.word(combat->damage_received[p],4);payload.word(combat->shots_fired[p],4);
        }
        payload.word(combat->boss_health,2);payload.word(combat->boss_delay,2);payload.word(combat->boss_target,1);
        payload.word(combat->clear_tick,8);payload.word(combat->lost,1);
        for(const auto& shot:combat->shots) {
            for(auto value:shot.position) payload.word(static_cast<std::uint32_t>(value),4);
            for(auto value:shot.velocity) payload.word(static_cast<std::uint32_t>(value),4);
            payload.word(shot.life,2);payload.word(shot.owner,1);
        }
    }
    if(program) {
        payload.word(combat->boss_program->phases.size(),1);
        for(const auto& phase:combat->boss_program->phases) {
            payload.word(phase.id,2);payload.word(phase.health,2);payload.word(phase.windup,2);
            payload.word(phase.recovery,2);payload.word(phase.speed,2);payload.word(phase.spread,2);
            payload.word(phase.shots,1);payload.word(phase.recovery_only,1);
        }
        if(patrol || parts) {
            payload.word(patrol?combat->boss_program->patrol->extent:0,2);
            payload.word(patrol?combat->boss_program->patrol->period:0,2);
        }
        if(parts) {
            payload.word(combat->boss_program->weak_points.size(),1);
            for(unsigned i=0;i<combat->boss_program->weak_points.size();++i) {
                const auto& part=combat->boss_program->weak_points[i];
                payload.word(part.id,2);payload.word(part.health,2);payload.word(part.radius,2);
                for(auto v:part.offset)payload.word(static_cast<std::uint16_t>(v),2);
                payload.word(combat->weak_point_health[i],2);
            }
        }
        payload.word(combat->boss_runtime.phase,1);payload.word(static_cast<unsigned>(combat->boss_runtime.stage),1);
        payload.word(combat->boss_runtime.locked_player,1);
        for(auto v:combat->boss_runtime.aim)payload.word(static_cast<std::uint32_t>(v),4);
    }
    if(lock_on) {
        for(const auto& lock:combat->locks){payload.word(lock.target,1);payload.word(lock.charge,1);}
        for(const auto& shot:combat->shots)payload.word(shot.lock_target,1);
    }
    Writer out;out.bytes.assign(magic.begin(),magic.end());
    const unsigned version=parts?7:patrol?6:program?5:interior?4:terrain?3:vehicles?2:1;
    const auto envelope=lock_on?9:ships?8:version;
    out.word(envelope,2);out.word(combat?1:0,2);out.word(envelope,4);out.word(manifest,4);out.word(payload.bytes.size()+((ships || lock_on)?3:0),4);
    if(ships || lock_on){out.word(version,1);for(const auto& pilot:flight.pilots)out.word(static_cast<unsigned>(pilot.ship),1);}
    out.bytes.insert(out.bytes.end(),payload.bytes.begin(),payload.bytes.end());
    out.word(checksum(out.bytes),8);
    if(out.bytes.size()>arena_save_limit) throw std::length_error("arena save exceeds bound");
    return out.bytes;
}
ArenaSavedState decode_arena_save(std::span<const std::uint8_t> bytes,std::uint32_t manifest,bool boss) {
    if(bytes.size()<32 || bytes.size()>arena_save_limit || !std::equal(magic.begin(),magic.end(),bytes.begin()))
        throw std::invalid_argument("invalid arena save header or size");
    Reader header{bytes,8};
    auto version=header.word(2);
    if((version<1 || version>11 || ((version>=5 && version<=7 || version>=9) && !boss)) || header.word(2)!=(boss?1U:0U) || header.word(4)!=version || header.word(4)!=manifest)
        throw std::invalid_argument("arena save version, mode, rules or content mismatch");
    const auto length=header.word(4);
    if(length!=bytes.size()-32) throw std::invalid_argument("arena save length mismatch");
    Reader trailer{bytes.last(8)};
    if(trailer.word(8)!=checksum(bytes.first(bytes.size()-8))) throw std::invalid_argument("arena save checksum mismatch");
    Reader in{bytes.subspan(24,static_cast<std::size_t>(length))};
    if(version==10 || version==11) {
        const auto base_length=in.word(4);
        if(base_length<32 || base_length>in.bytes.size()-in.offset)throw std::invalid_argument("invalid mech base length");
        const auto base=in.bytes.subspan(in.offset,static_cast<std::size_t>(base_length));in.offset+=base_length;
        // No recursive envelopes: exactly one canonical pre-mech combat save.
        Reader base_header{base,8};if(base_header.word(2)>9)throw std::invalid_argument("nested mech envelope");
        auto combat=std::get<ArenaCombatState>(decode_arena_save(base,manifest,true));ArenaMechState mechs;
        const auto count=in.word(1);if(!count || count>DockableVehicles::capacity)throw std::invalid_argument("invalid mech count");
        for(unsigned i=0;i<count;++i) {
            DockSite site;site.body.id=static_cast<std::uint32_t>(in.word(4));site.body.kind=static_cast<DockBodyKind>(in.word(1));site.body.maximum_health=static_cast<std::uint16_t>(in.word(2));
            for(auto* point:{&site.position,&site.half_extent,&site.socket_offset,&site.egress_offset})for(auto& v:*point)v=in.signed32();
            site.capture_half_extent=in.signed32();mechs.sites.push_back(site);
        }
        const bool tanks=std::any_of(mechs.sites.begin(),mechs.sites.end(),[](const auto& s){return s.body.kind==DockBodyKind::tank;});
        if(tanks!=(version==11))throw std::invalid_argument("ground body kind/save version mismatch");
        for(auto& point:mechs.spawn)for(auto& v:point)v=in.signed32();
        const auto size=in.word(4);if(size>16384 || size!=in.bytes.size()-in.offset)throw std::invalid_argument("invalid mech controller length");
        mechs.controller.assign(in.bytes.begin()+in.offset,in.bytes.end());combat.mechs=std::move(mechs);validate(combat);return combat;
    }
    ArenaShips ships{};
    const bool lock_on=version==9;
    if(version>=8) {
        version=in.word(1);for(auto& ship:ships){ship=static_cast<ArenaShip>(in.word(1));static_cast<void>(handling(ship));}
        if(version<1 || version>7 || (version>=5 && !boss) || (!lock_on && ships==ArenaShips{}))throw std::invalid_argument("invalid arena ship save layout");
    }
    auto flight=read_flight(in);
    for(unsigned p=0;p<2;++p)flight.pilots[p].ship=ships[p];
    if(version>=2) for(auto& pilot:flight.pilots) {
        pilot.vehicle=static_cast<ArenaVehicle>(in.word(1));pilot.transform_held=in.flag();
    }
    if(version>=3) for(auto& height:flight.terrain.elevations) height=static_cast<std::uint16_t>(in.word(2));
    if(version>=4) {
        const auto count=in.word(1);
        if((version==4 && !count) || count>ArenaInterior::capacity)throw std::invalid_argument("invalid interior save count");
        for(unsigned i=0;i<count;++i) {
            ArenaSolid solid;solid.id=static_cast<std::uint32_t>(in.word(2));
            for(auto& value:solid.minimum)value=in.signed16();
            for(auto& value:solid.maximum)value=in.signed16();
            if(!flight.interior.solids.empty() && solid.id<=flight.interior.solids.back().id)
                throw std::invalid_argument("interior save IDs must be strictly increasing");
            flight.interior.solids.push_back(solid);
        }
    }
    ArenaSavedState result=flight;
    if(boss) {
        ArenaCombatState combat;combat.flight=flight;
        for(unsigned p=0;p<2;++p) {
            combat.health[p]=static_cast<std::uint16_t>(in.word(2));combat.invulnerability[p]=static_cast<std::uint16_t>(in.word(2));
            combat.respawn[p]=static_cast<std::uint16_t>(in.word(2));combat.fire_delay[p]=static_cast<std::uint16_t>(in.word(2));
            combat.reserves[p]=static_cast<std::uint8_t>(in.word(1));combat.damage_dealt[p]=static_cast<std::uint32_t>(in.word(4));
            combat.damage_received[p]=static_cast<std::uint32_t>(in.word(4));combat.shots_fired[p]=static_cast<std::uint32_t>(in.word(4));
        }
        combat.boss_health=static_cast<std::uint16_t>(in.word(2));combat.boss_delay=static_cast<std::uint16_t>(in.word(2));
        combat.boss_target=static_cast<std::uint8_t>(in.word(1));combat.clear_tick=in.word(8);combat.lost=in.flag();
        for(auto& shot:combat.shots) {
            for(auto& value:shot.position) value=in.signed32();
            for(auto& value:shot.velocity) value=in.signed32();
            shot.life=static_cast<std::uint16_t>(in.word(2));shot.owner=static_cast<std::uint8_t>(in.word(1));
        }
        if(version>=5) {
            ArenaBossProgram program;const auto count=in.word(1);
            if(!count || count>8)throw std::invalid_argument("invalid saved boss phase count");
            for(unsigned i=0;i<count;++i) {
                ArenaBossPhase phase;phase.id=static_cast<std::uint16_t>(in.word(2));phase.health=static_cast<std::uint16_t>(in.word(2));
                phase.windup=static_cast<std::uint16_t>(in.word(2));phase.recovery=static_cast<std::uint16_t>(in.word(2));
                phase.speed=static_cast<std::uint16_t>(in.word(2));phase.spread=static_cast<std::uint16_t>(in.word(2));
                phase.shots=static_cast<std::uint8_t>(in.word(1));phase.recovery_only=in.flag();program.phases.push_back(phase);
            }
            if(version>=6) {
                const auto extent=static_cast<std::uint16_t>(in.word(2)),period=static_cast<std::uint16_t>(in.word(2));
                if(version==6 || extent || period)program.patrol=ArenaBossPatrol{extent,period};
            }
            if(version==7) {
                const auto count=in.word(1);if(!count || count>4)throw std::invalid_argument("invalid saved weak point count");
                for(unsigned i=0;i<count;++i) {
                    ArenaBossWeakPoint part;part.id=static_cast<std::uint16_t>(in.word(2));
                    part.health=static_cast<std::uint16_t>(in.word(2));part.radius=static_cast<std::uint16_t>(in.word(2));
                    for(auto& v:part.offset)v=in.signed16();
                    combat.weak_point_health[i]=static_cast<std::uint16_t>(in.word(2));program.weak_points.push_back(part);
                }
            }
            combat.boss_program=std::move(program);
            combat.boss_runtime.phase=static_cast<std::uint8_t>(in.word(1));
            combat.boss_runtime.stage=static_cast<ArenaBossStage>(in.word(1));
            combat.boss_runtime.locked_player=static_cast<std::uint8_t>(in.word(1));
            for(auto& v:combat.boss_runtime.aim)v=in.signed32();
        }
        if(lock_on) {
            combat.lock_on=true;
            for(auto& lock:combat.locks){lock.target=static_cast<std::uint8_t>(in.word(1));lock.charge=static_cast<std::uint8_t>(in.word(1));}
            for(auto& shot:combat.shots)shot.lock_target=static_cast<std::uint8_t>(in.word(1));
        }
        result=combat;
    }
    if(in.offset!=in.bytes.size()) throw std::invalid_argument("trailing arena save payload");
    validate(result);return result;
}
} // namespace starfox::simulation
