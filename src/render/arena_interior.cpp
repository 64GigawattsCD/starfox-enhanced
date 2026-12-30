#include "starfox/render/arena_interior.hpp"
#include <algorithm>
namespace starfox::render {
std::vector<ArenaInteriorSurface> arena_interior_surfaces(const simulation::ArenaInterior& interior) {
    interior.validate();std::vector<ArenaInteriorSurface> result;result.reserve(interior.solids.size()*6);
    for(const auto& solid:interior.solids)for(unsigned axis=0;axis<3;++axis)for(unsigned side=0;side<2;++side) {
        const auto u=(axis+1)%3,v=(axis+2)%3;ArenaInteriorSurface surface;
        surface.id=2048+solid.id*6+axis*2+side;
        std::array<int,3> center{};
        for(unsigned a=0;a<3;++a)center[a]=(solid.minimum[a]+solid.maximum[a])/2;
        center[axis]=side?solid.maximum[axis]:solid.minimum[axis];
        for(unsigned a=0;a<3;++a)surface.position[a]=center[a]*256;
        constexpr std::array<std::array<unsigned,2>,4> corners{{{0,0},{1,0},{1,1},{0,1}}};
        for(const auto corner:corners) {
            auto point=center;point[u]=corner[0]?solid.maximum[u]:solid.minimum[u];
            point[v]=corner[1]?solid.maximum[v]:solid.minimum[v];
            surface.shape.vertices.push_back({point[0]-center[0],point[1]-center[1],point[2]-center[2]});
        }
        surface.shape.word_coordinates.assign(4,true);
        surface.shape.colour_words={static_cast<std::uint16_t>(0xc000|(axis==1?(side?3:7):(axis==0?5:6)))};
        std::array<int,3> normal{};normal[axis]=side?127:-127;
        surface.shape.faces.push_back({-1,0,{normal[0],normal[1],normal[2]},
            side?std::vector<std::uint8_t>{0,1,2,3}:std::vector<std::uint8_t>{0,3,2,1}});
        result.push_back(std::move(surface));
    }
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    return result;
}
}
