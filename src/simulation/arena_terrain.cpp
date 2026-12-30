#include "starfox/simulation/arena_terrain.hpp"
#include <algorithm>
#include <stdexcept>

namespace starfox::simulation {
void ArenaTerrain::validate() const {
    if(std::any_of(elevations.begin(),elevations.end(),[](auto h){return h>512;}))
        throw std::invalid_argument("arena terrain elevation exceeds 512 world units");
}
bool ArenaTerrain::flat() const noexcept {
    return std::all_of(elevations.begin(),elevations.end(),[](auto h){return h==0;});
}
std::int32_t ArenaTerrain::surface_y(std::int32_t x,std::int32_t z) const noexcept {
    constexpr auto edge=half_width*unit,cell=spacing*unit;
    const auto qx=std::clamp(x,-edge,edge)+edge,qz=std::clamp(z,-edge,edge)+edge;
    const auto ix=std::min(qx/cell,7),iz=std::min(qz/cell,7);
    const auto u=qx-ix*cell,v=qz-iz*cell;
    const auto at=static_cast<unsigned>(iz)*side+static_cast<unsigned>(ix);
    const std::int64_t a=elevations[at],b=elevations[at+1],c=elevations[at+side],d=elevations[at+side+1];
    const auto weighted=u+v<=cell?a*(cell-u-v)+b*u+c*v:d*(u+v-cell)+c*(cell-u)+b*(cell-v);
    return -static_cast<std::int32_t>(weighted*unit/cell);
}
std::int32_t ArenaTerrain::highest_surface(std::array<std::int32_t,2> from,
    std::array<std::int32_t,2> to) const noexcept {
    constexpr auto edge=half_width*unit,cell=spacing*unit;
    // Queries outside the domain use the nearest border, like surface_y.
    for(auto& value:from)value=std::clamp(value,-edge,edge);
    for(auto& value:to)value=std::clamp(value,-edge,edge);
    auto highest=std::min(surface_y(from[0],from[1]),surface_y(to[0],to[1]));
    // A piecewise planar height function has extrema at segment endpoints and
    // triangle boundaries. Sample both Q8 neighbors around each rational crossing
    // conservatively; avoid floating-point decisions in movement/collision code.
    const auto crossing=[&](std::int64_t start,std::int64_t finish,std::int64_t boundary) {
        if(start==finish || boundary<std::min(start,finish) || boundary>std::max(start,finish))return;
        auto numerator=boundary-start,denominator=finish-start;
        if(denominator<0){denominator=-denominator;numerator=-numerator;}
        std::array<std::int32_t,2> point{};
        for(unsigned axis=0;axis<2;++axis) {
            const auto value=std::int64_t{from[axis]}*denominator+(std::int64_t{to[axis]}-from[axis])*numerator;
            auto quotient=value/denominator;
            if(value<0 && value%denominator) --quotient;
            point[axis]=static_cast<std::int32_t>(quotient);
        }
        for(int dx=0;dx<=1;++dx)for(int dz=0;dz<=1;++dz)
            highest=std::min(highest,surface_y(point[0]+dx,point[1]+dz));
    };
    for(int line=-4;line<=4;++line) {
        crossing(from[0],to[0],line*cell);
        crossing(from[1],to[1],line*cell);
    }
    for(int line=-7;line<=7;++line)
        crossing(std::int64_t{from[0]}+from[1],std::int64_t{to[0]}+to[1],line*cell);
    return highest;
}

std::optional<ArenaTerrainContact> ArenaTerrain::shot_contact(
    std::array<std::int32_t,3> from,std::array<std::int32_t,3> to) const {
    constexpr std::int64_t edge=half_width*unit,cell=spacing*unit;
    std::array<std::int64_t,3> delta{};
    for(unsigned i=0;i<3;++i) {
        delta[i]=std::int64_t{to[i]}-from[i];
        if(from[i]<-16512*unit || from[i]>16512*unit || to[i]<-16512*unit || to[i]>16512*unit
            || delta[i]<-128*unit || delta[i]>128*unit)
            throw std::invalid_argument("terrain shot query outside bounded coordinates or velocity");
    }
    struct Fraction {std::int64_t n,d;};
    std::array<Fraction,35> cuts{};unsigned count=2;cuts[0]={0,1};cuts[1]={1,1};
    const auto crossing=[&](std::int64_t start,std::int64_t change,std::int64_t boundary) {
        if(!change)return;
        auto n=boundary-start,d=change;if(d<0){d=-d;n=-n;}
        if(n>0 && n<d)cuts[count++]={n,d};
    };
    for(int line=-4;line<=4;++line) {
        crossing(from[0],delta[0],line*cell);crossing(from[2],delta[2],line*cell);
    }
    for(int line=-7;line<=7;++line)crossing(std::int64_t{from[0]}+from[2],delta[0]+delta[2],line*cell);
    std::sort(cuts.begin(),cuts.begin()+count,[](auto a,auto b){return a.n*b.d<b.n*a.d;});
    const auto contact=[&](Fraction t) {
        ArenaTerrainContact hit;hit.numerator=t.n;hit.denominator=t.d;
        for(unsigned i=0;i<3;++i)hit.position[i]=from[i]+static_cast<std::int32_t>(delta[i]*t.n/t.d);
        return hit;
    };
    // Between grid/diagonal crossings, ground clearance is affine in t.
    // Pick that triangle using the exact rational midpoint; then solve its
    // plane directly, avoiding rounded endpoint heights and missed thin ridges.
    for(unsigned i=1;i<count;++i) {
        const auto lo=cuts[i-1],hi=cuts[i];
        if(lo.n*hi.d==hi.n*lo.d)continue;
        const Fraction mid{lo.n*hi.d+hi.n*lo.d,2*lo.d*hi.d};
        std::array<std::int64_t,2> origin{},velocity{},cell_index{},fraction{};
        for(unsigned axis=0;axis<2;++axis) {
            const auto source=axis==0?0:2;
            auto coordinate=std::int64_t{from[source]}*mid.d+delta[source]*mid.n;
            origin[axis]=from[source];velocity[axis]=delta[source];
            if(coordinate<=-edge*mid.d) {coordinate=-edge*mid.d;origin[axis]=-edge;velocity[axis]=0;}
            if(coordinate>=edge*mid.d) {coordinate=edge*mid.d;origin[axis]=edge;velocity[axis]=0;}
            const auto shifted=coordinate+edge*mid.d;
            cell_index[axis]=std::min<std::int64_t>(shifted/(cell*mid.d),7);
            fraction[axis]=shifted-cell_index[axis]*cell*mid.d;
        }
        const auto at=static_cast<unsigned>(cell_index[1]*side+cell_index[0]);
        const std::int64_t a=elevations[at],b=elevations[at+1],c=elevations[at+side],d=elevations[at+side+1];
        const bool lower=fraction[0]+fraction[1]<=cell*mid.d;
        const auto base=lower?a:b+c-d,cx=lower?b-a:d-c,cz=lower?c-a:d-b;
        const auto intercept=std::int64_t{from[1]}*cell+unit*(base*cell
            +cx*(origin[0]+edge-cell_index[0]*cell)+cz*(origin[1]+edge-cell_index[1]*cell));
        const auto slope=delta[1]*cell+unit*(cx*velocity[0]+cz*velocity[1]);
        if(intercept*lo.d+slope*lo.n>=0)return contact(lo);
        if(intercept*hi.d+slope*hi.n>=0)return contact({-intercept,slope});
    }
    return std::nullopt;
}
}
