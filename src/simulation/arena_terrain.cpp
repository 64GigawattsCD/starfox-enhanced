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
}
