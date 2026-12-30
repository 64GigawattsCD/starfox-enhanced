#include "starfox/render/arena_terrain.hpp"
#include <cmath>

namespace starfox::render {
assets::Shape arena_terrain_model(const simulation::ArenaTerrain& terrain) {
    terrain.validate();assets::Shape shape;
    shape.colour_words={0xc009,0xc003};
    for(unsigned z=0;z<terrain.side;++z)for(unsigned x=0;x<terrain.side;++x)
        shape.vertices.push_back({static_cast<int>(x)*terrain.spacing-terrain.half_width,
            -static_cast<int>(terrain.elevations[z*terrain.side+x]),
            static_cast<int>(z)*terrain.spacing-terrain.half_width});
    shape.word_coordinates.resize(shape.vertices.size(),true);
    const auto triangle=[&](std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t colour) {
        const auto& p=shape.vertices[a];const auto& q=shape.vertices[b];const auto& r=shape.vertices[c];
        const double ux=q.x-p.x,uy=q.y-p.y,uz=q.z-p.z,vx=r.x-p.x,vy=r.y-p.y,vz=r.z-p.z;
        const double nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
        const auto length=std::sqrt(nx*nx+ny*ny+nz*nz);
        const assets::Vec3i normal{static_cast<int>(std::lround(nx*127/length)),
            static_cast<int>(std::lround(ny*127/length)),static_cast<int>(std::lround(nz*127/length))};
        shape.faces.push_back({-1,colour,normal,{a,b,c}});
    };
    for(unsigned z=0;z+1<terrain.side;++z)for(unsigned x=0;x+1<terrain.side;++x) {
        const auto a=static_cast<std::uint8_t>(z*terrain.side+x),b=static_cast<std::uint8_t>(a+1);
        const auto c=static_cast<std::uint8_t>(a+terrain.side),d=static_cast<std::uint8_t>(c+1);
        const auto colour=static_cast<std::uint8_t>((x+z)%2);
        triangle(a,b,c,colour);triangle(b,d,c,colour);
    }
    return shape;
}
std::vector<ArenaTerrainPatch> arena_terrain_patches(const simulation::ArenaTerrain& terrain) {
    const auto mesh=arena_terrain_model(terrain);
    std::vector<ArenaTerrainPatch> patches;patches.reserve(mesh.faces.size());
    for(const auto& face:mesh.faces) {
        ArenaTerrainPatch patch;assets::Vec3i center{};
        for(auto index:face.vertex_indices) {
            const auto& vertex=mesh.vertices[index];
            center.x+=vertex.x;center.y+=vertex.y;center.z+=vertex.z;
        }
        center.x/=3;center.y/=3;center.z/=3;
        patch.position={center.x*256,center.y*256,center.z*256};
        patch.shape.colour_words=mesh.colour_words;
        for(auto index:face.vertex_indices) {
            const auto& vertex=mesh.vertices[index];
            patch.shape.vertices.push_back({vertex.x-center.x,vertex.y-center.y,vertex.z-center.z});
        }
        patch.shape.word_coordinates.assign(3,true);
        patch.shape.faces.push_back({-1,face.colour_id,face.normal,{0,1,2}});
        patches.push_back(std::move(patch));
    }
    return patches;
}
}
