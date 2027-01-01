#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
#include <optional>
#include "starfox/simulation/arena_terrain.hpp"
#include "starfox/simulation/arena_interior.hpp"
namespace starfox::simulation {
struct ArenaBossPatrol {
    std::uint16_t extent{},period{}; // X excursion in world units; full cycle in source ticks
    void validate() const {
        if(!extent || extent>512 || period<32 || period>1024 || period%4 || 4U*extent>32U*period)
            throw std::invalid_argument("invalid arena boss patrol");
    }
    [[nodiscard]] std::int32_t offset_q8(std::uint64_t ticks) const noexcept {
        const int t=static_cast<int>(ticks%period),quarter=period/4;
        const int ramp=t<quarter?t:t<3*quarter?2*quarter-t:t-4*quarter;
        return ramp*int(extent)*256/quarter;
    }
    bool operator==(const ArenaBossPatrol&) const = default;
};
struct ArenaBossPhase {
    std::uint16_t id{},health{},windup{},recovery{},speed{},spread{};
    std::uint8_t shots{1};
    bool recovery_only{};
    bool operator==(const ArenaBossPhase&) const = default;
};
struct ArenaBossWeakPoint {
    std::uint16_t id{},health{},radius{};
    std::array<std::int16_t,3> offset{}; // world units relative to core
    bool operator==(const ArenaBossWeakPoint&) const = default;
};
struct ArenaBossProgram {
    std::vector<ArenaBossPhase> phases;
    std::optional<ArenaBossPatrol> patrol;
    std::vector<ArenaBossWeakPoint> weak_points;
    void validate() const {
        if(patrol)patrol->validate();
        if(weak_points.size()>4)throw std::invalid_argument("boss supports at most four weak points");
        const auto separated=[](const auto& a,const auto& b,unsigned radius) {
            std::int64_t distance{};for(unsigned axis=0;axis<3;++axis) {
                const auto delta=std::int64_t{a[axis]}-b[axis];distance+=delta*delta;
            }
            return distance>std::int64_t{radius}*radius;
        };
        for(unsigned i=0;i<weak_points.size();++i) {
            const auto& part=weak_points[i];
            if(!part.id || !part.health || part.health>1024 || part.radius<16 || part.radius>96)
                throw std::invalid_argument("invalid boss weak point");
            for(auto v:part.offset)if(v<-512 || v>512)throw std::invalid_argument("weak point offset outside bounds");
            if(!separated(part.offset,std::array<std::int16_t,3>{},120+part.radius+1))
                throw std::invalid_argument("weak point overlaps core");
            for(unsigned j=0;j<i;++j)
                if(part.id==weak_points[j].id || !separated(part.offset,weak_points[j].offset,part.radius+weak_points[j].radius+1))
                    throw std::invalid_argument("weak point IDs or volumes overlap");
        }
        if(phases.empty() || phases.size()>8)throw std::invalid_argument("boss needs 1..8 phases");
        for(unsigned i=0;i<phases.size();++i) {
            const auto& p=phases[i];
            if(!p.id || !p.health || p.health>4096 || !p.windup || p.windup>120
                || !p.recovery || p.recovery>120 || !p.speed || p.speed>128
                || (p.shots!=1 && p.shots!=3 && p.shots!=5) || p.spread>512
                || (p.shots==1)!=(p.spread==0) || (i && p.health>=phases[i-1].health))
                throw std::invalid_argument("invalid arena boss phase");
            for(unsigned j=0;j<i;++j)if(phases[j].id==p.id)throw std::invalid_argument("duplicate boss phase ID");
        }
    }
    [[nodiscard]] unsigned phase_at(unsigned health) const noexcept {
        unsigned index=0;while(index+1<phases.size() && health<=phases[index+1].health)++index;return index;
    }
    bool operator==(const ArenaBossProgram&) const = default;
};
enum class ArenaBossStage : std::uint8_t {ready,windup,recovery};
struct ArenaBossRuntime {
    std::uint8_t phase{};
    ArenaBossStage stage{ArenaBossStage::ready};
    std::uint8_t locked_player{2};
    std::array<std::int32_t,3> aim{};
    bool operator==(const ArenaBossRuntime&) const = default;
};
// Content identity for input recordings, not authentication.
inline std::string arena_boss_replay_identity(const ArenaBossProgram& program) {
    program.validate();std::uint64_t value=14695981039346656037ULL;
    const auto word=[&](unsigned v) {for(unsigned i=0;i<4;++i){value^=static_cast<std::uint8_t>(v>>(i*8));value*=1099511628211ULL;}};
    word(static_cast<unsigned>(program.phases.size()));
    for(const auto& p:program.phases) {word(p.id);word(p.health);word(p.windup);word(p.recovery);word(p.speed);word(p.spread);word(p.shots);word(p.recovery_only);}
    if(program.patrol) {word(program.patrol->extent);word(program.patrol->period);}
    if(!program.weak_points.empty()) {
        word(program.patrol.has_value());word(static_cast<unsigned>(program.weak_points.size()));
        for(const auto& p:program.weak_points) {word(p.id);word(p.health);word(p.radius);for(auto v:p.offset)word(static_cast<std::uint16_t>(v));}
    }
    return std::string(!program.weak_points.empty()?"ALL_RANGE_PROGRAM_V3_":program.patrol?"ALL_RANGE_PROGRAM_V2_":"ALL_RANGE_PROGRAM_V1_")+std::to_string(value);
}
inline ArenaBossProgram pulse_sentry_program() {
    return {{{1,360,16,20,32,0,1,true},{2,240,12,16,40,128,3,true},{3,120,8,12,48,128,5,true}}};
}
inline ArenaBossProgram patrol_sentry_program() {
    auto program=pulse_sentry_program();program.patrol=ArenaBossPatrol{96,120};return program;
}
inline ArenaBossProgram shield_sentry_program() {
    auto program=pulse_sentry_program();
    program.weak_points={{11,40,40,{-56,-16,-240}},{12,40,40,{56,-16,-240}}};return program;
}
inline std::array<std::int32_t,3> arena_weak_point_position(std::array<std::int32_t,3> core,const ArenaBossWeakPoint& point) noexcept {
    for(unsigned axis=0;axis<3;++axis)core[axis]+=point.offset[axis]*256;
    return core;
}
inline std::array<std::int32_t,3> arena_boss_position(const ArenaTerrain& terrain,
    const std::optional<ArenaBossProgram>& program,std::uint64_t ticks) noexcept {
    const auto x=program && program->patrol?program->patrol->offset_q8(ticks):0;
    return {x,terrain.surface_y(x,0)-256*256,0};
}
// Highest point (smallest Y) of the triangulated terrain over a rectangle.
// Linear faces reach extrema at clipped corners or triangle-edge crossings.
inline std::int32_t arena_terrain_ceiling(const ArenaTerrain& terrain,int x0,int x1,int z0,int z1) {
    constexpr int cell=1024*256;
    const auto index=[](int v){return v/cell-(v%cell<0);};
    std::int32_t result=0;
    const auto sample=[&](int x,int z){result=std::min(result,terrain.surface_y(x,z));};
    for(int cx=index(x0);cx<=index(x1);++cx)for(int cz=index(z0);cz<=index(z1);++cz) {
        const int left=std::max(x0,cx*cell),right=std::min(x1,(cx+1)*cell);
        const int near=std::max(z0,cz*cell),far=std::min(z1,(cz+1)*cell);
        const int diagonal=(cx+cz+1)*cell;
        for(int x:{left,right}) {
            sample(x,near);sample(x,far);
            const int z=diagonal-x;if(z>=near && z<=far)sample(x,z);
        }
        for(int z:{near,far}) {
            const int x=diagonal-z;if(x>=left && x<=right)sample(x,z);
        }
    }
    return result;
}
inline void validate_arena_boss_layout(const ArenaInterior& interior,const ArenaTerrain& terrain,
    const std::optional<ArenaBossProgram>& program) {
    validate_arena_sentry_layout(interior,terrain);
    if(program)program->validate();
    if(program)for(const auto& part:program->weak_points) {
        auto from=arena_weak_point_position(arena_boss_position(terrain,program,0),part);
        const unsigned period=program->patrol?program->patrol->period:1;
        for(unsigned tick=0;tick<=period;++tick) {
            const auto to=arena_weak_point_position(arena_boss_position(terrain,program,tick),part);
            const int radius=part.radius*256;
            const auto ceiling=arena_terrain_ceiling(terrain,std::min(from[0],to[0])-radius,std::max(from[0],to[0])+radius,
                std::min(from[2],to[2])-radius,std::max(from[2],to[2])+radius);
            if(std::max(from[1],to[1])+radius>=ceiling)
                throw std::invalid_argument("boss weak point intersects terrain");
            if(!interior.solids.empty() && interior.sweep(from,to,{radius,radius,radius}))
                throw std::invalid_argument("boss weak point intersects interior");
            from=to;
        }
    }
    if(!program || !program->patrol || interior.solids.empty())return;
    auto from=arena_boss_position(terrain,program,0);
    for(unsigned tick=1;tick<=program->patrol->period;++tick) {
        const auto to=arena_boss_position(terrain,program,tick);
        if(interior.sweep(from,to,{120*256,120*256,120*256}))
            throw std::invalid_argument("arena boss patrol intersects interior geometry");
        from=to;
    }
}
}
