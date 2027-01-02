#pragma once
#include "starfox/assets/shape.hpp"
#include "starfox/simulation/dockable_world.hpp"
#include "starfox/render/generated/dockable_mech_data.hpp"
#include <cmath>
namespace starfox::render {
// Original persistent chassis; no Arwing geometry or simulation state is changed.
inline assets::Shape dockable_mech_model(const simulation::DockSite& site,unsigned occupant,bool wreck) {
    if(occupant>2 || site.half_extent[0]<1 || site.half_extent[1]<1 || site.half_extent[2]<1)
        throw std::invalid_argument("invalid displayed mech body");
    assets::Shape shape;shape.name="Kestrel Dock Chassis";
    shape.colour_words={std::uint16_t(wreck?0xc00a:0xc00d),std::uint16_t(wreck?0xc001:0xc00b),0xc001,
        std::uint16_t(wreck?0xc004:occupant==1?0xc003:occupant==2?0xc009:0xc005),std::uint16_t(wreck?0xc002:occupant?0xc00f:0xc005)};
    for(const auto& p:dockable_mech_data::vertices)
        shape.vertices.push_back({p[0]*site.half_extent[0]/32,p[1]*site.half_extent[1]/104,p[2]*site.half_extent[2]/32});
    for(const auto& f:dockable_mech_data::faces) {
        const auto visibility=static_cast<std::int16_t>(shape.visibilities.size());
        shape.visibilities.push_back({f.vertices[0],f.vertices[1],f.vertices[2]});
        // Inverse-transpose the native inward normal for authored nonuniform scales.
        const std::array<double,3> normal{double(f.normal[0])*32/site.half_extent[0],double(f.normal[1])*104/site.half_extent[1],double(f.normal[2])*32/site.half_extent[2]};
        const auto length=std::sqrt(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]);
        assets::Vec3i n{int(std::lround(normal[0]*127/length)),int(std::lround(normal[1]*127/length)),int(std::lround(normal[2]*127/length))};
        shape.faces.push_back({visibility,f.colour,n,{f.vertices[0],f.vertices[1],f.vertices[2]}});
    }
    shape.word_coordinates.resize(shape.vertices.size(),true);return shape;
}
} // namespace starfox::render
