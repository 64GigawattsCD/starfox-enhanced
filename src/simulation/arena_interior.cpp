#include "starfox/simulation/arena_interior.hpp"
#include <algorithm>
#include <stdexcept>
namespace starfox::simulation {
namespace {
struct Fraction {std::int64_t n{},d{1};};
bool less(Fraction a,Fraction b) {return a.n*b.d<b.n*a.d;}
bool equal(Fraction a,Fraction b) {return a.n*b.d==b.n*a.d;}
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
}
