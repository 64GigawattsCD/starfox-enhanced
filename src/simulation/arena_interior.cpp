#include "starfox/simulation/arena_interior.hpp"
#include "starfox/simulation/arena_terrain.hpp"
#include <algorithm>
#include <stdexcept>
namespace starfox::simulation {
namespace {
struct Fraction {std::int64_t n{},d{1};};
bool less(Fraction a,Fraction b) {return a.n*b.d<b.n*a.d;}
bool equal(Fraction a,Fraction b) {return a.n*b.d==b.n*a.d;}
}
void validate_arena_sentry_layout(const ArenaInterior& interior,const ArenaTerrain& terrain) {
    interior.validate();terrain.validate();
    if(interior.solids.empty())return;
    for(const int x:{-48,48,-192,192}) {
        std::array<std::int32_t,3> site{x*256,0,-1400*256};
        site[1]=terrain.surface_y(site[0],site[2])-256*256;
        if(interior.sweep(site,site,{24*256,24*256,24*256},ArenaContactMode::enter))
            throw std::invalid_argument("interior obstructs arena entry or respawn");
    }
    const std::array<std::int32_t,3> boss{0,terrain.surface_y(0,0)-256*256,0};
    if(interior.sweep(boss,boss,{120*256,120*256,120*256},ArenaContactMode::enter))
        throw std::invalid_argument("interior obstructs sentry volume");
}
void ArenaInterior::validate() const {
    if(solids.size()>capacity)throw std::invalid_argument("interior exceeds 32 solids");
    for(unsigned i=0;i<solids.size();++i) {
        const auto& solid=solids[i];
        if(!solid.id || solid.id>65535)throw std::invalid_argument("interior solid ID out of range");
        for(unsigned j=0;j<i;++j)if(solids[j].id==solid.id)
            throw std::invalid_argument("duplicate interior solid ID");
        for(unsigned axis=0;axis<3;++axis)
            if(solid.minimum[axis]<-8192 || solid.maximum[axis]>8192
                || solid.minimum[axis]>=solid.maximum[axis])
                throw std::invalid_argument("interior solid bounds out of range");
    }
}
std::optional<ArenaSolidContact> ArenaInterior::sweep(
    std::array<std::int32_t,3> from,std::array<std::int32_t,3> to,
    std::array<std::int32_t,3> half_extent,ArenaContactMode mode) const {
    validate();
    if(mode!=ArenaContactMode::touch && mode!=ArenaContactMode::enter)
        throw std::invalid_argument("invalid interior contact mode");
    for(unsigned axis=0;axis<3;++axis)
        if(from[axis]<-16512*256 || from[axis]>16512*256
            || to[axis]<-16512*256 || to[axis]>16512*256
            || half_extent[axis]<0 || half_extent[axis]>128*256)
            throw std::invalid_argument("interior sweep out of range");
    const bool open=mode==ArenaContactMode::enter;
    std::optional<ArenaSolidContact> best;
    for(const auto& solid:solids) {
        Fraction entry{0,1},exit{1,1};
        std::array<std::int8_t,3> normal{},initial_normal{};
        bool missed=false,inside=true;
        for(unsigned axis=0;axis<3;++axis) {
            const std::int64_t low=solid.minimum[axis]*256-half_extent[axis];
            const std::int64_t high=solid.maximum[axis]*256+half_extent[axis];
            const std::int64_t origin=from[axis],delta=std::int64_t{to[axis]}-origin;
            inside&=origin>low && origin<high;
            if(origin==low)initial_normal[axis]=-1;
            if(origin==high)initial_normal[axis]=1;
            if(!delta) {
                if(open?(origin<=low || origin>=high):(origin<low || origin>high)) {missed=true;break;}
                continue;
            }
            const Fraction near=delta>0?Fraction{low-origin,delta}:Fraction{origin-high,-delta};
            const Fraction far=delta>0?Fraction{high-origin,delta}:Fraction{origin-low,-delta};
            const auto sign=static_cast<std::int8_t>(delta>0?-1:1);
            if(less(entry,near)) {entry=near;normal={};normal[axis]=sign;}
            else if(equal(entry,near))normal[axis]=sign;
            if(less(far,exit))exit=far;
            if(less(exit,entry) || (open && equal(entry,exit))) {missed=true;break;}
        }
        if(missed)continue;
        if(best) {
            const Fraction previous{best->numerator,best->denominator};
            if(less(previous,entry) || (equal(previous,entry) && best->id<solid.id))continue;
        }
        ArenaSolidContact contact;contact.id=solid.id;contact.normal=normal;
        contact.numerator=entry.n;contact.denominator=entry.d;contact.starts_inside=inside;
        if(entry.n==0 && !inside)contact.normal=initial_normal;
        for(unsigned axis=0;axis<3;++axis)
            contact.position[axis]=from[axis]+static_cast<std::int32_t>(
                (std::int64_t{to[axis]}-from[axis])*entry.n/entry.d);
        best=contact;
    }
    return best;
}
ArenaMotion ArenaInterior::move(std::array<std::int32_t,3> from,
    std::array<std::int32_t,3> to,std::array<std::int32_t,3> half_extent) const {
    if(sweep(from,from,half_extent,ArenaContactMode::enter))
        throw std::invalid_argument("interior movement starts inside a solid");
    ArenaMotion result;result.position=from;
    for(unsigned iteration=0;iteration<3;++iteration) {
        const auto hit=sweep(result.position,to,half_extent,ArenaContactMode::enter);
        if(!hit) {result.position=to;break;}
        if(hit->starts_inside)throw std::logic_error("interior slide entered a solid");
        // The exact contact lies on integer box planes, but rounding its other
        // coordinates can bend the approach through a different nearby box.
        // Try the at most eight adjacent lattice points and validate the whole
        // rounded segment. Never accept a free endpoint with an obstructed path.
        bool safe=false;
        for(unsigned mask=0;mask<8;++mask) {
            auto candidate=hit->position;
            for(unsigned axis=0;axis<3;++axis) {
                const auto delta=std::int64_t{to[axis]}-result.position[axis];
                if((mask&(1U<<axis)) && (delta*hit->numerator)%hit->denominator)
                    candidate[axis]+=delta>0?1:-1;
            }
            if(!sweep(result.position,candidate,half_extent,ArenaContactMode::enter)) {
                result.position=candidate;safe=true;break;
            }
        }
        if(!safe) {result.precision_stop=true;break;}
        result.path[result.path_size++]=result.position;
        bool constrained=false;
        for(unsigned axis=0;axis<3;++axis)if(hit->normal[axis]) {
            // A previously blocked axis has zero remaining delta and cannot
            // be a new entry axis. Every pass therefore consumes a free axis.
            if(to[axis]!=result.position[axis])constrained=true;
            result.blocked[axis]=true;to[axis]=result.position[axis];
        }
        if(!constrained)throw std::logic_error("interior slide made no constraint progress");
    }
    // With three independent axes blocked there can be no remaining movement.
    // Every accepted contact point and its entire rounded approach have been
    // validated, including paths near tied/overlapping boxes.
    if(sweep(result.position,result.position,half_extent,ArenaContactMode::enter))
        throw std::logic_error("interior movement ended inside a solid");
    if(!result.path_size || result.path[result.path_size-1]!=result.position)
        result.path[result.path_size++]=result.position;
    return result;
}

}
