#include "starfox/render/arena_presentation.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace starfox::render {
namespace {
bool continuous_vehicle_change(const simulation::AllRangePilot& a,
    const simulation::AllRangePilot& b,const simulation::ArenaTerrain& terrain) {
    using V=simulation::ArenaVehicle;
    const bool begin_landing=a.vehicle==V::flight && (b.vehicle==V::landing || b.vehicle==V::walker);
    const bool begin_takeoff=a.vehicle==V::walker && b.vehicle==V::taking_off;
    const bool finish_landing=a.vehicle==V::landing && b.vehicle==V::walker;
    const bool finish_takeoff=a.vehicle==V::taking_off && b.vehicle==V::flight;
    if(!(begin_landing || begin_takeoff || finish_landing || finish_takeoff))return false;
    if((begin_landing || begin_takeoff) && (!b.transform_held || a.transform_held))return false;
    if(a.position[0]!=b.position[0] || a.position[2]!=b.position[2] || a.yaw!=b.yaw
        || b.pitch || b.bank || b.speed!=(finish_takeoff?12*256:0))return false;
    const auto target=terrain.surface_y(a.position[0],a.position[2])
        +(begin_landing || finish_landing?-24:-128)*256;
    const auto expected=a.position[1]+std::clamp(target-a.position[1],-16*256,16*256);
    if(b.position[1]!=expected)return false;
    if(b.vehicle==V::walker || finish_takeoff)return expected==target;
    return expected!=target;
}
}

void ArenaPresentation::observe(const simulation::AllRangeState& flight,
    const simulation::ArenaCombatState* combat,std::uint64_t scene,bool snap) {
    const std::optional<simulation::ArenaCombatState> next=combat?std::optional{*combat}:std::nullopt;
    if(!snap && current_ && scene==scene_ && flight==*current_ && next==combat_)return;
    const bool adjacent=!snap && current_ && scene==scene_ && flight.ticks>current_->ticks
        && flight.ticks-current_->ticks==1 && flight.terrain==current_->terrain && flight.interior==current_->interior && bool(next)==bool(combat_);
    previous_=adjacent?current_:std::nullopt;
    previous_combat_=adjacent?combat_:std::nullopt;
    current_=flight;combat_=next;scene_=scene;
}
ArenaVisualState ArenaPresentation::sample(double alpha) const {
    if(!current_)throw std::logic_error("arena presentation has no observed state");
    if(!std::isfinite(alpha))throw std::invalid_argument("invalid arena interpolation fraction");
    ArenaVisualState result{*current_,combat_};
    result.alpha=std::clamp(alpha,0.,1.);
    if(!previous_ || result.alpha==1)return result;
    result.previous=previous_;
    const auto blend=[&](std::int32_t a,std::int32_t b) {
        return static_cast<std::int32_t>(std::lround(a+(double(b)-a)*result.alpha));
    };
    for(unsigned p=0;p<2;++p) {
        const auto& a=previous_->pilots[p];const auto& b=current_->pilots[p];
        if(!a.active || !b.active || (a.vehicle!=b.vehicle
            && !continuous_vehicle_change(a,b,current_->terrain)))continue;
        bool teleport=false;
        for(unsigned axis=0;axis<3;++axis)teleport|=std::abs(std::int64_t{b.position[axis]}-a.position[axis])>128*256;
        if(teleport)continue;
        auto& pose=result.flight.pilots[p];result.blend_pilot[p]=true;
        for(unsigned axis=0;axis<3;++axis)pose.position[axis]=blend(a.position[axis],b.position[axis]);
        int turn=static_cast<std::uint16_t>(b.yaw-a.yaw);if(turn>=32768)turn-=65536;
        pose.yaw=static_cast<std::uint16_t>(a.yaw+std::lround(turn*result.alpha));
        pose.pitch=static_cast<std::int16_t>(blend(a.pitch,b.pitch));
        pose.bank=static_cast<std::int16_t>(blend(a.bank,b.bank));pose.speed=blend(a.speed,b.speed);
        const auto floor=result.flight.terrain.surface_y(pose.position[0],pose.position[2])-24*256;
        if(a.vehicle==simulation::ArenaVehicle::walker && b.vehicle==simulation::ArenaVehicle::walker)pose.position[1]=floor;
        else if(!result.flight.terrain.flat())pose.position[1]=std::min(pose.position[1],floor);
    }
    if(result.combat) {
        result.combat->flight=result.flight;
        for(unsigned i=0;i<result.combat->shots.size();++i) {
            auto& shot=result.combat->shots[i];const auto& old=previous_combat_->shots[i];
            if(!shot.life || !old.life || old.life!=shot.life+1 || old.owner!=shot.owner || old.velocity!=shot.velocity)continue;
            bool continued=true;
            for(unsigned axis=0;axis<3;++axis)continued&=old.position[axis]+old.velocity[axis]==shot.position[axis];
            if(continued)for(unsigned axis=0;axis<3;++axis)shot.position[axis]=blend(old.position[axis],shot.position[axis]);
        }
    }
    return result;
}
}
