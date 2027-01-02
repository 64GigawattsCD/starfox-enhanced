#include "starfox/render/walker_model.hpp"
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <stdexcept>

namespace starfox::render {
assets::Shape walker_model(const simulation::AllRangePilot& pilot,
    std::uint64_t ticks,const simulation::TrigTables& trig,unsigned player,int turn) {
    if(player>1) throw std::invalid_argument("walker model player out of range");
    const auto turn_limit=simulation::handling(pilot.ship).walker_yaw;
    if(turn< -turn_limit || turn>turn_limit)throw std::invalid_argument("walker turn step out of range");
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
    const bool turning=pilot.active && pilot.vehicle==simulation::ArenaVehicle::walker && !pilot.speed && turn;
    const auto pace=turning?8:std::min<std::int64_t>(16,std::abs(std::int64_t{pilot.speed})/256);
    const auto phase=static_cast<std::uint16_t>((ticks%8)*(pace>=12?16384:8192));
    const int swing=(walking || turning)?static_cast<int>(trig.sin_q15(phase)*pace/32768):0;
    for(unsigned leg=0;leg<2;++leg) {
        const int step=(leg?-swing:swing)*(turning?(turn<0?-1:1):(pilot.speed<0?-1:1));
        const int lift=(walking || turning)?std::max(0,step/2):0;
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
namespace {
void check_deployment(double value) {
    if(!std::isfinite(value) || value<0 || value>1)
        throw std::invalid_argument("walker deployment must be in [0,1]");
}
}
double walker_deployment(const simulation::AllRangePilot& pilot,const simulation::ArenaTerrain& terrain) {
    if(pilot.vehicle==simulation::ArenaVehicle::flight)return 0;
    if(pilot.vehicle==simulation::ArenaVehicle::walker)return 1;
    const auto height=(double(terrain.surface_y(pilot.position[0],pilot.position[2]))-pilot.position[1])/256.;
    return std::clamp((128.-height)/104.,0.,1.);
}
assets::Shape folding_ship_model(const assets::Shape& source,double deployment) {
    check_deployment(deployment);
    auto shape=source;
    const auto remaining=1.-deployment;
    const auto fold=[&](auto& vertices) {for(auto& vertex:vertices) {
        // Fold the wings down/in toward the chassis, then retract the flight
        // shell as the walker body deploys. At zero the native mesh is exact.
        vertex.y=static_cast<int>(std::lround((vertex.y+std::abs(double(vertex.x))*deployment*.35)*remaining));
        vertex.x=static_cast<int>(std::lround(vertex.x*remaining*remaining));
        vertex.z=static_cast<int>(std::lround(vertex.z*remaining));
    }};
    fold(shape.vertices);
    for(auto& frame:shape.frames)fold(frame.vertices);
    return shape;
}
assets::Shape deploying_walker_model(const assets::Shape& source,double deployment) {
    check_deployment(deployment);
    auto shape=source;
    const auto deploy=[&](auto& vertices) {for(unsigned i=0;i<vertices.size();++i) {
        auto& vertex=vertices[i];
        const bool limb=i>=8 && i<56;
        const auto extent=limb?deployment:std::min(1.,deployment*2.);
        vertex.x=static_cast<int>(std::lround(vertex.x*extent));
        vertex.y=static_cast<int>(std::lround(-8+(vertex.y+8)*extent));
        vertex.z=static_cast<int>(std::lround(vertex.z*extent));
    }};
    deploy(shape.vertices);
    for(auto& frame:shape.frames)deploy(frame.vertices);
    return shape;
}

}
