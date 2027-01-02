#pragma once
#include "starfox/assets/shape.hpp"
#include "starfox/simulation/dockable_world.hpp"
#include <cmath>
#include <numbers>
namespace starfox::render {
// Original compact tracked docking body. Geometry is presentation-only; yaw is
// relative to the hull, while pitch articulates only the forward gun barrel.
inline assets::Shape dockable_tank_model(const simulation::DockSite& site,unsigned occupant,bool wreck,
    std::uint16_t relative_yaw=0,std::int16_t pitch=0) {
    if(site.body.kind!=simulation::DockBodyKind::tank || occupant>2
        || site.half_extent[0]<1 || site.half_extent[1]<1 || site.half_extent[2]<1)
        throw std::invalid_argument("invalid displayed tank body");
    assets::Shape shape;shape.name="Kestrel Tracked Dock";
    shape.colour_words={std::uint16_t(wreck?0xc00a:0xc00d),0xc001,0xc00b,
        std::uint16_t(wreck?0xc004:occupant==1?0xc003:occupant==2?0xc009:0xc005),
        std::uint16_t(wreck?0xc002:occupant?0xc00f:0xc005)};
    const auto box=[&](int x,int y,int z,int w,int h,int d,unsigned colour,bool turret=false,bool gun=false) {
        const auto first=static_cast<std::uint8_t>(shape.vertices.size());
        for(auto v:std::array<assets::Vec3i,8>{{{x-w,y-h,z-d},{x+w,y-h,z-d},{x+w,y+h,z-d},{x-w,y+h,z-d},
            {x-w,y-h,z+d},{x+w,y-h,z+d},{x+w,y+h,z+d},{x-w,y+h,z+d}}}) {
            double px=v.x,py=v.y,pz=v.z;
            if(gun){const double a=pitch*(2*std::numbers::pi/65536),dy=py+8;
                py=-8+dy*std::cos(a)+pz*std::sin(a);pz=pz*std::cos(a)-dy*std::sin(a);}
            if(turret){const double a=relative_yaw*(2*std::numbers::pi/65536),dx=px;
                px=dx*std::cos(a)+pz*std::sin(a);pz=pz*std::cos(a)-dx*std::sin(a);}
            // Uniform horizontal scaling keeps every heading inside the fixed
            // conservative hull envelope, including non-square authored sites.
            const double horizontal=std::min(site.half_extent[0],site.half_extent[2])/48.;
            shape.vertices.push_back({int(std::lround(px*horizontal)),int(std::lround(py*site.half_extent[1]/32.)),int(std::lround(pz*horizontal))});
        }
        for(auto quad:std::array<std::array<unsigned,4>,6>{{{0,3,2,1},{4,5,6,7},{0,4,7,3},{1,2,6,5},{0,1,5,4},{3,7,6,2}}})
            for(const auto tri:std::array<std::array<unsigned,3>,2>{{{quad[0],quad[1],quad[2]},{quad[0],quad[2],quad[3]}}}) {
                const auto a=std::uint8_t(first+tri[0]),b=std::uint8_t(first+tri[1]),c=std::uint8_t(first+tri[2]);
                const auto va=shape.vertices[a],vb=shape.vertices[b],vc=shape.vertices[c];
                const double ux=vb.x-va.x,uy=vb.y-va.y,uz=vb.z-va.z,vx=vc.x-va.x,vy=vc.y-va.y,vz=vc.z-va.z;
                const double nx=uz*vy-uy*vz,ny=ux*vz-uz*vx,nz=uy*vx-ux*vy,length=std::sqrt(nx*nx+ny*ny+nz*nz);
                if(!length)continue;
                const auto visibility=static_cast<std::int16_t>(shape.visibilities.size());
                shape.visibilities.push_back({a,b,c});
                shape.faces.push_back({visibility,static_cast<std::uint8_t>(colour),
                    {int(std::lround(nx*127/length)),int(std::lround(ny*127/length)),int(std::lround(nz*127/length))},{a,b,c}});
            }
    };
    box(0,4,0,18,12,25,0);
    for(int side:{-1,1}) {
        box(side*25,14,0,9,18,32,1);
        box(side*25,10,0,7,10,28,2);
        for(int z:{-22,-11,0,11,22})box(side*33,14,z,1,11,3,3);
        box(side*15,-14,-5,4,6,19,3); // open docking cradle beneath separate Arwing
    }
    box(0,-7,0,12,7,12,0,true);
    box(0,-8,21,3,3,9,3,true,true);
    box(0,-10,-18,8,2,3,4);
    shape.word_coordinates.resize(shape.vertices.size(),true);return shape;
}
}
