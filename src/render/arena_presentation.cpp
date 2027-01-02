#include "starfox/render/arena_presentation.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace starfox::render {
namespace {
std::optional<std::array<std::int32_t,3>> path_position(
    const simulation::AllRangePilot& old,const simulation::AllRangePilot& now,
    const simulation::ArenaMotion& motion,const simulation::AllRangeState& state,double alpha) {
    using Point=std::array<std::int32_t,3>;
    std::array<double,4> lengths{};double total{};auto from=old.position;
    for(unsigned s=0;s<motion.path_size;++s) {
        for(unsigned a=0;a<3;++a)lengths[s]=std::max(lengths[s],std::abs(double(motion.path[s][a])-from[a]));
        total+=lengths[s];from=motion.path[s];
    }
    if(!total)return now.position;
    auto travel=alpha*total;from=old.position;
    for(unsigned s=0;s<motion.path_size;++s) {
        if(travel>lengths[s] && s+1<motion.path_size) {travel-=lengths[s];from=motion.path[s];continue;}
        const auto fraction=lengths[s]?std::clamp(travel/lengths[s],0.,1.):0.;
        std::array<double,3> exact{};
        for(unsigned a=0;a<3;++a)exact[a]=from[a]+(double(motion.path[s][a])-from[a])*fraction;
        // Adjacent Q8 candidates avoid rounding the visible body into corners.
        // Check the whole approach, including any terrain-height adjustment.
        for(unsigned mask=0;mask<8;++mask) {
            Point point{};
            for(unsigned a=0;a<3;++a)point[a]=static_cast<int>((mask&(1U<<a))?std::ceil(exact[a]):std::floor(exact[a]));
            const auto floor=state.terrain.surface_y(point[0],point[2])-24*256;
            if(old.vehicle==simulation::ArenaVehicle::walker && now.vehicle==simulation::ArenaVehicle::walker)point[1]=floor;
            else point[1]=std::min(point[1],floor);
            if(!state.interior.sweep(from,point,simulation::AllRangeFlight::body_half_extent,
                simulation::ArenaContactMode::enter))return point;
        }
        return std::nullopt;
    }
    return std::nullopt;
}
simulation::ArenaGroundController mech_controller(const simulation::ArenaCombatState& state) {
    const auto& saved=*state.mechs;
    simulation::ArenaGroundController result{simulation::DockableWorld(saved.sites,state.flight.interior,saved.spawn),state.flight.terrain};
    result.load_state(saved.controller);return result;
}
// Conservative swept envelopes include both endpoint poses, even if a neighbour
// snaps this frame. Rejecting a blend is preferable to drawing through a hull.
bool envelopes_overlap(simulation::DockPoint a,simulation::DockPoint b,simulation::DockPoint extent,
    simulation::DockPoint c,simulation::DockPoint d,simulation::DockPoint other) {
    for(unsigned axis=0;axis<3;++axis)
        if(std::max(a[axis],b[axis])+extent[axis]<=std::min(c[axis],d[axis])-other[axis]
            || std::max(c[axis],d[axis])+other[axis]<=std::min(a[axis],b[axis])-extent[axis])return false;
    return true;
}
simulation::DockPoint q8(simulation::DockPoint value) {for(auto& axis:value)axis*=256;return value;}
void sample_mechs(ArenaVisualState& result,const simulation::ArenaCombatState& now,
                  const simulation::ArenaCombatState* before) {
    const auto current=mech_controller(now);const auto& world=current.world();
    const bool compatible=before && before->mechs && before->mechs->sites==now.mechs->sites
        && before->mechs->spawn==now.mechs->spawn;
    const auto previous=compatible?std::optional{mech_controller(*before)}:std::nullopt;
    const auto blend=[&](int a,int b){return static_cast<int>(std::lround(a+(double(b)-a)*result.alpha));};
    auto yaw=[&](std::uint16_t a,std::uint16_t b){int turn=static_cast<std::uint16_t>(b-a);if(turn>=32768)turn-=65536;
        return static_cast<std::uint16_t>(a+std::lround(turn*result.alpha));};
    for(unsigned i=0;i<world.sites().size();++i) {
        const auto& site=world.sites()[i];const auto to=world.body_positions()[i];
        ArenaMechPose pose{site.body.id,to,current.drive(i).hull_yaw,false,current.drive(i).aim_yaw,current.drive(i).pitch};
        if(previous && result.alpha<1) {
            const auto& old=previous->world();const auto from=old.body_positions()[i];
            bool safe=bool(old.ownership().bodies[i].health)==bool(world.ownership().bodies[i].health);
            for(unsigned p=0;p<2;++p)safe&=(old.ownership().cores[p].body==site.body.id)==(world.ownership().cores[p].body==site.body.id);
            auto point=to;for(unsigned a=0;a<3;++a){safe&=std::abs(to[a]-from[a])<=64*256;point[a]=blend(from[a],to[a]);}
            point[1]=(site.body.kind==simulation::DockBodyKind::tank
                ?simulation::tank_support_y(now.flight.terrain,point,site.half_extent)
                :now.flight.terrain.surface_y(point[0],point[2]))-site.half_extent[1]*256;
            const auto extent=q8(site.half_extent);
            safe&=!now.flight.interior.sweep(from,point,extent,simulation::ArenaContactMode::enter)
                && !now.flight.interior.sweep(point,to,extent,simulation::ArenaContactMode::enter);
            for(unsigned j=0;j<world.sites().size();++j)if(j!=i)
                safe&=!envelopes_overlap(from,point,extent,old.body_positions()[j],world.body_positions()[j],q8(world.sites()[j].half_extent));
            for(unsigned p=0;p<2;++p)if(world.ownership().cores[p].body!=site.body.id && now.flight.pilots[p].active)
                safe&=!envelopes_overlap(from,point,extent,old.cores()[p],world.cores()[p],{24*256,24*256,24*256});
            for(unsigned p=0;p<2;++p)if(world.ownership().cores[p].body==site.body.id) {
                auto core=point;for(unsigned a=0;a<3;++a)core[a]+=site.socket_offset[a]*256;
                const simulation::DockPoint core_extent{24*256,24*256,24*256};
                safe&=!now.flight.interior.sweep(old.cores()[p],core,core_extent,simulation::ArenaContactMode::enter)
                    && !now.flight.interior.sweep(core,world.cores()[p],core_extent,simulation::ArenaContactMode::enter);
                for(unsigned j=0;j<world.sites().size();++j)if(j!=i)
                    safe&=!envelopes_overlap(old.cores()[p],core,core_extent,old.body_positions()[j],world.body_positions()[j],q8(world.sites()[j].half_extent));
            }
            if(safe){pose.position=point;pose.yaw=yaw(previous->drive(i).hull_yaw,pose.yaw);pose.aim_yaw=yaw(previous->drive(i).aim_yaw,pose.aim_yaw);
                pose.gun_pitch=static_cast<std::int16_t>(blend(previous->drive(i).pitch,pose.gun_pitch));pose.blended=true;}
        }
        result.mechs.push_back(pose);
    }
    for(unsigned p=0;p<2;++p) {
        const auto body=world.ownership().cores[p].body;
        const bool stable=previous && previous->world().ownership().cores[p].body==body
            && before->flight.pilots[p].active && now.flight.pilots[p].active;
        auto& pose=result.flight.pilots[p];
        if(!stable){pose=now.flight.pilots[p];result.blend_pilot[p]=false;continue;}
        if(body) {
            for(unsigned i=0;i<world.sites().size();++i)if(world.sites()[i].body.id==body) {
                pose=now.flight.pilots[p];result.blend_pilot[p]=result.mechs[i].blended;
                if(!result.mechs[i].blended)continue;
                for(unsigned a=0;a<3;++a)pose.position[a]=result.mechs[i].position[a]+world.sites()[i].socket_offset[a]*256;
                pose.yaw=result.mechs[i].aim_yaw;pose.pitch=result.mechs[i].gun_pitch;
            }
        } else {
            bool safe=result.blend_pilot[p];
            for(unsigned i=0;i<world.sites().size();++i)
                safe&=!envelopes_overlap(before->flight.pilots[p].position,now.flight.pilots[p].position,{24*256,24*256,24*256},
                    previous->world().body_positions()[i],world.body_positions()[i],q8(world.sites()[i].half_extent));
            if(!safe){pose=now.flight.pilots[p];result.blend_pilot[p]=false;}
        }
    }
}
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
        || b.pitch || b.bank || b.speed!=(finish_takeoff?simulation::handling(b.ship).minimum*256:0))return false;
    const auto target=terrain.surface_y(a.position[0],a.position[2])
        +(begin_landing || finish_landing?-24:-128)*256;
    const auto expected=a.position[1]+std::clamp(target-a.position[1],-16*256,16*256);
    if(b.position[1]!=expected)return false;
    if(b.vehicle==V::walker || finish_takeoff)return expected==target;
    return expected!=target;
}
}

void ArenaPresentation::observe(const simulation::AllRangeState& flight,
    const simulation::ArenaCombatState* combat,std::uint64_t scene,bool snap,
    const std::array<simulation::ArenaMotion,2>* motions) {
    const std::optional<simulation::ArenaCombatState> next=combat?std::optional{*combat}:std::nullopt;
    const bool unchanged=current_ && scene==scene_ && flight==*current_ && next==combat_;
    if(!snap && unchanged)return;
    const auto held_turn=snap && unchanged?walker_turn_:std::array<int,2>{};
    const bool adjacent=!snap && current_ && scene==scene_ && flight.ticks>current_->ticks
        && flight.ticks-current_->ticks==1 && flight.terrain==current_->terrain && flight.interior==current_->interior && bool(next)==bool(combat_)
        && (!next || (next->boss_program==combat_->boss_program && next->lock_on==combat_->lock_on
            && bool(next->mechs)==bool(combat_->mechs)
            && (!next->mechs || (next->mechs->sites==combat_->mechs->sites && next->mechs->spawn==combat_->mechs->spawn))));
    previous_=adjacent?current_:std::nullopt;
    previous_combat_=adjacent?combat_:std::nullopt;
    previous_walker_turn_=adjacent?walker_turn_:std::array<int,2>{};
    // Pausing snaps pose interpolation, but keeps the current frozen foot pose.
    walker_turn_=held_turn;
    if(adjacent)for(unsigned p=0;p<2;++p) {
        const auto& a=current_->pilots[p];const auto& b=flight.pilots[p];
        if(!a.active || !b.active || a.ship!=b.ship || a.vehicle!=simulation::ArenaVehicle::walker
            || b.vehicle!=simulation::ArenaVehicle::walker || b.speed || a.position!=b.position)continue;
        int turn=static_cast<std::uint16_t>(b.yaw-a.yaw);if(turn>=32768)turn-=65536;
        if(std::abs(turn)==simulation::handling(b.ship).walker_yaw)walker_turn_[p]=turn;
    }
    motions_={};
    if(adjacent && motions && !flight.interior.solids.empty())for(unsigned p=0;p<2;++p) {
        const auto& path=(*motions)[p];auto from=current_->pilots[p].position;
        bool valid=path.path_size>0 && path.path_size<=path.path.size()
            && path.position==flight.pilots[p].position;
        if(valid)valid=path.path[path.path_size-1]==path.position;
        try {
            for(unsigned s=0;valid && s<path.path_size;++s) {
                valid=!flight.interior.sweep(from,path.path[s],simulation::AllRangeFlight::body_half_extent,
                    simulation::ArenaContactMode::enter);from=path.path[s];
            }
        } catch(const std::invalid_argument&) {valid=false;}
        if(valid)motions_[p]=path;
    }
    current_=flight;combat_=next;scene_=scene;
}
ArenaVisualState ArenaPresentation::sample(double alpha) const {
    if(!current_)throw std::logic_error("arena presentation has no observed state");
    if(!std::isfinite(alpha))throw std::invalid_argument("invalid arena interpolation fraction");
    ArenaVisualState result{*current_,combat_};
    result.alpha=std::clamp(alpha,0.,1.);
    if(combat_)result.boss_position=simulation::arena_boss_position(current_->terrain,combat_->boss_program,current_->ticks);
    result.walker_turn=walker_turn_;result.previous_walker_turn=previous_walker_turn_;
    if(!previous_ || result.alpha==1) {
        if(combat_ && combat_->mechs)sample_mechs(result,*combat_,nullptr);
        return result;
    }
    result.previous=previous_;
    const auto blend=[&](std::int32_t a,std::int32_t b) {
        return static_cast<std::int32_t>(std::lround(a+(double(b)-a)*result.alpha));
    };
    if(result.boss_position) {
        const auto old=simulation::arena_boss_position(previous_->terrain,previous_combat_->boss_program,previous_->ticks);
        for(unsigned axis=0;axis<3;++axis)(*result.boss_position)[axis]=blend(old[axis],(*result.boss_position)[axis]);
    }
    for(unsigned p=0;p<2;++p) {
        const auto& a=previous_->pilots[p];const auto& b=current_->pilots[p];
        if(!a.active || !b.active || a.ship!=b.ship || (a.vehicle!=b.vehicle
            && !continuous_vehicle_change(a,b,current_->terrain)))continue;
        bool teleport=false;
        for(unsigned axis=0;axis<3;++axis)teleport|=std::abs(std::int64_t{b.position[axis]}-a.position[axis])>128*256;
        if(teleport)continue;
        auto& pose=result.flight.pilots[p];
        if(!current_->interior.solids.empty()) {
            if(!motions_[p])continue;
            const auto position=path_position(a,b,*motions_[p],*current_,result.alpha);
            if(!position)continue;
            pose.position=*position;
        } else for(unsigned axis=0;axis<3;++axis)pose.position[axis]=blend(a.position[axis],b.position[axis]);
        result.blend_pilot[p]=true;
        int turn=static_cast<std::uint16_t>(b.yaw-a.yaw);if(turn>=32768)turn-=65536;
        pose.yaw=static_cast<std::uint16_t>(a.yaw+std::lround(turn*result.alpha));
        pose.pitch=static_cast<std::int16_t>(blend(a.pitch,b.pitch));
        pose.bank=static_cast<std::int16_t>(blend(a.bank,b.bank));pose.speed=blend(a.speed,b.speed);
        const auto floor=result.flight.terrain.surface_y(pose.position[0],pose.position[2])-24*256;
        if(a.vehicle==simulation::ArenaVehicle::walker && b.vehicle==simulation::ArenaVehicle::walker)pose.position[1]=floor;
        else if(!result.flight.terrain.flat())pose.position[1]=std::min(pose.position[1],floor);
    }
    if(combat_ && combat_->mechs)sample_mechs(result,*combat_,previous_combat_?&*previous_combat_:nullptr);
    if(result.combat) {
        result.combat->flight=result.flight;
        for(unsigned i=0;i<result.combat->shots.size();++i) {
            auto& shot=result.combat->shots[i];const auto& old=previous_combat_->shots[i];
            if(!shot.life || !old.life || old.life!=shot.life+1 || old.owner!=shot.owner || old.lock_target!=shot.lock_target
                || (!shot.lock_target && old.velocity!=shot.velocity))continue;
            bool continued=true;
            for(unsigned axis=0;axis<3;++axis)continued&=old.position[axis]+shot.velocity[axis]==shot.position[axis];
            if(continued)for(unsigned axis=0;axis<3;++axis)shot.position[axis]=blend(old.position[axis],shot.position[axis]);
        }
    }
    return result;
}
}
