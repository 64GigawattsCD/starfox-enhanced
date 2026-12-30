#include "starfox/render/walker_model.hpp"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace starfox::render {
assets::Shape walker_model(const simulation::AllRangePilot& pilot,
    std::uint64_t ticks,const simulation::TrigTables& trig,unsigned player) {
    if(player>1) throw std::invalid_argument("walker model player out of range");
    assets::Shape shape;
    shape.colour_words={0xc00e,static_cast<std::uint16_t>(player?0xc009:0xc003)};
    const auto box=[&](int x,int y,int z,int w,int h,int d,unsigned colour) {
        const auto first=static_cast<std::uint8_t>(shape.vertices.size());
        shape.vertices.insert(shape.vertices.end(),{{x-w,y-h,z-d},{x+w,y-h,z-d},{x+w,y+h,z-d},{x-w,y+h,z-d},
            {x-w,y-h,z+d},{x+w,y-h,z+d},{x+w,y+h,z+d},{x-w,y+h,z+d}});
        for(auto face:std::array<std::array<std::uint8_t,4>,6>{{{0,3,2,1},{4,5,6,7},{0,4,7,3},{1,2,6,5},{0,1,5,4},{3,7,6,2}}}) {
            for(auto& vertex:face) vertex+=first;
            shape.faces.push_back({-1,static_cast<std::uint8_t>(colour),{0,0,127},{face[0],face[1],face[2],face[3]}});
        }
    };
    box(0,-8,0,20,12,24,0);
    const bool walking=pilot.active && pilot.vehicle==simulation::ArenaVehicle::walker && pilot.speed!=0;
    const auto pace=std::min<std::int64_t>(16,std::abs(std::int64_t{pilot.speed})/256);
    const auto phase=static_cast<std::uint16_t>((ticks%8)*(pace>=12?16384:8192));
    const int swing=walking?static_cast<int>(trig.sin_q15(phase)*pace/32768):0;
    for(unsigned leg=0;leg<2;++leg) {
        const int step=(leg?-swing:swing)*(pilot.speed<0?-1:1);
        const int lift=walking?std::max(0,step/2):0;
        const int x=leg?14:-14;
        box(x,6-lift/2,step/3,5,6,6,1);      // hip to knee
        box(x,16-lift,step*2/3,5,5,6,0);    // knee to ankle
        box(x,21-lift,step,7,3,12,1);       // planted sole stays at y=24
    }
    const auto gun_begin=shape.vertices.size();
    box(0,-10,32,5,5,20,1);
    if(pilot.pitch) {
        const auto sine=trig.sin_q15(static_cast<std::uint16_t>(pilot.pitch));
        const auto cosine=trig.cos_q15(static_cast<std::uint16_t>(pilot.pitch));
        for(auto i=gun_begin;i<shape.vertices.size();++i) {
            auto& vertex=shape.vertices[i];
            const auto y=vertex.y+10,z=vertex.z-12;
            vertex.y=-10+static_cast<int>((std::int64_t{y}*cosine+std::int64_t{z}*sine)/32768);
            vertex.z=12+static_cast<int>((std::int64_t{z}*cosine-std::int64_t{y}*sine)/32768);
        }
    }
    shape.word_coordinates.resize(shape.vertices.size(),true);
    return shape;
}
}
