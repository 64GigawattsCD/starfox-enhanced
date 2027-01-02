#include "starfox/simulation/arena_combat.hpp"
#include <algorithm>
#include <stdexcept>
#include <numeric>
#include <limits>

namespace starfox::simulation {
namespace {
using Point=std::array<std::int32_t,3>;
constexpr int unit=256;
// Swept point/sphere contact, in Q8. Products fit int64 for the bounded arena
// and <=128-unit/tick shots. No floating-point result feeds gameplay.
bool touches(const Point& from,const Point& to,const Point& center,int radius) {
    std::int64_t length{},projection{};
    Point delta{};
    for(unsigned i=0;i<3;++i) {
        delta[i]=to[i]-from[i];
        length+=std::int64_t{delta[i]}*delta[i];
        projection+=std::int64_t{center[i]-from[i]}*delta[i];
    }
    projection=std::clamp<std::int64_t>(projection,0,length);
    std::int64_t distance{};
    for(unsigned i=0;i<3;++i) {
        const auto closest=from[i]+(length?std::int64_t{delta[i]}*projection/length:0);
        const auto difference=closest-center[i];distance+=difference*difference;
    }
    return distance<=std::int64_t{radius*unit}*(radius*unit);
}
// Interior collision paths use distance along each resolved segment as their
// within-tick time parameter. This avoids sweeping a pilot through a solid
// corner along the straight chord between its old and new positions.
bool touches_motion(const Point& shot_from,const Point& velocity,
    const Point& pilot_from,const ArenaMotion& motion,std::int64_t stop_n,std::int64_t stop_d,int radius=24) {
    std::array<std::int64_t,4> lengths{};std::int64_t total{};auto prior=pilot_from;
    for(unsigned s=0;s<motion.path_size;++s) {
        for(unsigned axis=0;axis<3;++axis)
            lengths[s]=std::max(lengths[s],std::abs(std::int64_t{motion.path[s][axis]}-prior[axis]));
        total+=lengths[s];prior=motion.path[s];
    }
    if(!total) {
        Point from{},to{};
        for(unsigned axis=0;axis<3;++axis) {
            from[axis]=shot_from[axis]-pilot_from[axis];
            to[axis]=from[axis]+static_cast<int>(std::int64_t{velocity[axis]}*stop_n/stop_d);
        }
        return touches(from,to,{},radius);
    }
    std::int64_t elapsed{};prior=pilot_from;
    for(unsigned s=0;s<motion.path_size;++s) {
        const auto length=lengths[s];
        if(!length) {prior=motion.path[s];continue;}
        if(elapsed*stop_d>stop_n*total)break;
        const auto end_n=std::min((elapsed+length)*stop_d,stop_n*total);
        const auto end_d=total*stop_d;
        Point from{},to{};
        for(unsigned axis=0;axis<3;++axis) {
            from[axis]=shot_from[axis]+static_cast<int>(std::int64_t{velocity[axis]}*elapsed/total)-prior[axis];
            const auto pilot_end=prior[axis]+std::int64_t{motion.path[s][axis]-prior[axis]}
                *(end_n-elapsed*stop_d)/(length*stop_d);
            to[axis]=shot_from[axis]+static_cast<int>(std::int64_t{velocity[axis]}*end_n/end_d)
                -static_cast<int>(pilot_end);
        }
        if(touches(from,to,{},radius))return true;
        elapsed+=length;prior=motion.path[s];
    }
    return false;
}
std::uint64_t square_root(std::uint64_t value) {
    std::uint64_t root{},bit=std::uint64_t{1}<<62;
    while(bit>value) bit>>=2;
    while(bit) {if(value>=root+bit) {value-=root+bit;root=(root>>1)+bit;} else root>>=1;bit>>=2;}
    return root;
}
Point aim(const Point& origin,const Point& target,int speed) {
    Point delta{};std::uint64_t length{};
    for(unsigned i=0;i<3;++i) {delta[i]=target[i]-origin[i];length+=std::int64_t{delta[i]}*delta[i];}
    const auto divisor=std::max<std::uint64_t>(1,square_root(length));
    for(auto& value:delta) value=static_cast<std::int32_t>(std::int64_t{value}*speed*unit/static_cast<std::int64_t>(divisor));
    return delta;
}
Point combat_target(const AllRangeState& flight,const std::optional<ArenaGroundController>& mechs,unsigned p) {
    if(mechs) {
        const auto& world=mechs->world();const auto body=world.ownership().cores[p].body;
        for(unsigned i=0;i<world.sites().size();++i)
            if(world.sites()[i].body.id==body && world.ownership().bodies[i].health)return world.body_positions()[i];
    }
    return flight.pilots[p].position;
}
std::optional<Point> lock_point(const ArenaCombatState& state,unsigned target,bool alive=true) {
    if(!target || target>5)return std::nullopt;
    const auto boss=arena_boss_position(state.flight.terrain,state.boss_program,state.flight.ticks);
    if(target==1)return !alive || state.boss_health?std::optional{boss}:std::nullopt;
    const auto index=target-2;
    if(!state.boss_program || index>=state.boss_program->weak_points.size() || (alive && !state.weak_point_health[index]))return std::nullopt;
    return arena_weak_point_position(boss,state.boss_program->weak_points[index]);
}
bool lock_available(const ArenaCombatState& state,unsigned target) {
    return lock_point(state,target).has_value() && (target!=1 || std::none_of(state.weak_point_health.begin(),state.weak_point_health.end(),[](auto hp){return hp!=0;}));
}
bool terrain_occludes(const ArenaTerrain& terrain,const Point& from,const Point& to) {
    // Reuse the bounded projectile query without widening its integer arithmetic
    // contract. Adjacent pieces share endpoints, including fractional Q8 steps.
    std::int64_t extent=0;
    for(unsigned a=0;a<3;++a)extent=std::max(extent,std::abs(std::int64_t{to[a]}-from[a]));
    const auto pieces=std::max<std::int64_t>(1,(extent+128*unit-1)/(128*unit));
    auto prior=from;
    for(std::int64_t part=1;part<=pieces;++part) {
        Point endpoint{};
        for(unsigned a=0;a<3;++a)endpoint[a]=from[a]+static_cast<int>((std::int64_t{to[a]}-from[a])*part/pieces);
        if(terrain.shot_contact(prior,endpoint))return true;
        prior=endpoint;
    }
    return false;
}
void acquire_lock(ArenaCombatState& state,unsigned p,const AllRangeControls& controls,const TrigTables& trig) {
    auto& lock=state.locks[p];
    if(!state.lock_on || !state.health[p] || !controls.connected || !controls.lock){lock={};return;}
    const auto& pilot=state.flight.pilots[p];
    const auto pitch=static_cast<std::uint16_t>(pilot.pitch);
    const auto horizontal=trig.cos_q15(pitch);
    const Point forward{static_cast<int>(std::int64_t{horizontal}*trig.sin_q15(pilot.yaw)/32768),trig.sin_q15(pitch),
        static_cast<int>(std::int64_t{horizontal}*trig.cos_q15(pilot.yaw)/32768)};
    const auto eligible=[&](unsigned target)->std::optional<std::int64_t> {
        if(!lock_available(state,target))return std::nullopt;
        const auto point=*lock_point(state,target);std::int64_t qdistance=0,distance=0,dot=0,forward_length=0;
        for(unsigned a=0;a<3;++a) {
            const auto qdelta=std::int64_t{point[a]}-pilot.position[a];qdistance+=qdelta*qdelta;
            const auto delta=qdelta/unit;distance+=delta*delta;dot+=delta*forward[a];forward_length+=std::int64_t{forward[a]}*forward[a];
        }
        // 2048-unit range and a 30-degree forward cone. World-unit products
        // keep the exact integer cone comparison within int64 bounds.
        if(qdistance>std::int64_t{2048*unit}*(2048*unit) || dot<=0 || dot*dot*4<distance*forward_length*3)return std::nullopt;
        if(terrain_occludes(state.flight.terrain,pilot.position,point) || state.flight.interior.sweep(pilot.position,point))return std::nullopt;
        return qdistance;
    };
    unsigned selected=0;std::int64_t nearest=std::numeric_limits<std::int64_t>::max();
    if(lock.target && eligible(lock.target))selected=lock.target;
    else for(unsigned target=1;target<=5;++target)if(const auto distance=eligible(target);distance && *distance<nearest){selected=target;nearest=*distance;}
    if(!selected){lock={};return;}
    lock.charge=static_cast<std::uint8_t>(selected==lock.target?std::min<unsigned>(arena_lock_ticks,lock.charge+1):1);
    lock.target=static_cast<std::uint8_t>(selected);
}
}
std::array<std::int32_t,3> ArenaCombat::sentry_position(const ArenaTerrain& terrain) noexcept {
    auto point=boss_position;point[1]+=terrain.surface_y(point[0],point[2]);return point;
}
ArenaCombat::ArenaCombat(ArenaTerrain terrain,ArenaInterior interior,std::optional<ArenaBossProgram> program,ArenaShips ships,bool lock_on,std::vector<DockSite> mechs,std::optional<std::array<DockPoint,2>> entry) :flight_(2,{},terrain,{},ships) {
    state_.lock_on=lock_on;
    if(program) {program->validate();state_.boss_health=program->phases.front().health;state_.boss_delay=0;state_.boss_program=std::move(program);}
    if(state_.boss_program)for(unsigned i=0;i<state_.boss_program->weak_points.size();++i)
        state_.weak_point_health[i]=state_.boss_program->weak_points[i].health;
    auto initial=flight_.state();
    initial.pilots[0].position={-48*unit,-256*unit,-1400*unit};
    initial.pilots[1].position={48*unit,-256*unit,-1400*unit};
    for(auto& pilot:initial.pilots)pilot.position[1]+=terrain.surface_y(pilot.position[0],pilot.position[2]);
    if(entry) {
        if(mechs.empty())throw std::invalid_argument("ground entry requires authored bodies");
        for(unsigned p=0;p<2;++p)initial.pilots[p].position=(*entry)[p];
    }
    initial.interior=std::move(interior);
    auto ready=state_;ready.flight=std::move(initial);
    if(!mechs.empty()) {
        ArenaMechState setup;setup.spawn={ready.flight.pilots[0].position,ready.flight.pilots[1].position};
        ArenaGroundController controller{DockableWorld(std::move(mechs),ready.flight.interior,setup.spawn),terrain};
        setup.sites=controller.world().sites();setup.controller=controller.save_state();ready.mechs=std::move(setup);
    }
    restore(ready);
}
bool ArenaCombat::spawn(ArenaShot shot) {
    for(auto& slot:state_.shots) if(!slot.life) {slot=shot;return true;}
    return false;
}
std::array<std::uint32_t,2> ArenaCombat::dock_targets() const {
    std::array<std::uint32_t,2> targets{};if(!mechs_)return targets;
    const auto& world=mechs_->world();
    for(unsigned p=0;p<2;++p)if(!world.ownership().cores[p].body) {
        std::int64_t nearest=std::int64_t{160*256}*(160*256);
        for(unsigned i=0;i<world.sites().size();++i) {
            const auto& site=world.sites()[i];if(!world.ownership().bodies[i].health)continue;
            std::int64_t distance=0;
            for(unsigned a=0;a<3;++a){const auto delta=std::int64_t{world.cores()[p][a]}-world.body_positions()[i][a]-site.socket_offset[a]*256;distance+=delta*delta;}
            if(distance<nearest){nearest=distance;targets[p]=site.body.id;}
        }
    }
    return targets;
}
void ArenaCombat::sync_mechs() {
    if(!mechs_)return;
    state_.mechs->controller=mechs_->save_state();
}
void ArenaCombat::hurt(unsigned player,unsigned damage) {
    if(!state_.health[player] || state_.invulnerability[player]) return;
    const auto applied=std::min<unsigned>(state_.health[player],damage);
    state_.health[player]-=static_cast<std::uint16_t>(applied);
    if(mechs_)mechs_->damage_core(player,applied);
    state_.damage_received[player]+=applied;state_.invulnerability[player]=10;
    if(!state_.health[player]) {
        state_.locks[player]={};
        state_.flight.pilots[player].active=false;
        if(state_.reserves[player]) {--state_.reserves[player];state_.respawn[player]=60;}
    }
}
void ArenaCombat::restore(const ArenaCombatState& next) {
    auto replacement=flight_;replacement.restore(next.flight);
    std::optional<ArenaGroundController> mech_replacement;
    if(next.mechs) {
        const auto& saved=*next.mechs;
        mech_replacement.emplace(DockableWorld(saved.sites,next.flight.interior,saved.spawn),next.flight.terrain);
        mech_replacement->load_state(saved.controller);
        const auto& world=mech_replacement->world();
        if(world.ownership().ticks!=next.flight.ticks || world.sites()!=saved.sites)
            throw std::invalid_argument("mech/combat clock or layout differs");
        for(unsigned p=0;p<2;++p) {
            const auto& pilot=next.flight.pilots[p];
            if(pilot.position!=world.cores()[p] || next.health[p]!=world.ownership().cores[p].health
                || pilot.vehicle!=ArenaVehicle::flight || pilot.transform_held)
                throw std::invalid_argument("mech/combat core differs");
        }
    }
    validate_arena_boss_layout(next.flight.interior,next.flight.terrain,next.boss_program);
    const auto maximum=next.boss_program?(next.boss_program->validate(),next.boss_program->phases.front().health):240U;
    if(!next.boss_program && next.boss_runtime!=ArenaBossRuntime{})throw std::invalid_argument("legacy boss has authored runtime state");
    if(next.boss_program) {
        const auto& runtime=next.boss_runtime;
        if(runtime.phase!=next.boss_program->phase_at(next.boss_health) || runtime.stage>ArenaBossStage::recovery)
            throw std::invalid_argument("invalid boss phase state");
        const auto& phase=next.boss_program->phases[runtime.phase];
        if(runtime.stage==ArenaBossStage::ready) {
            if(next.boss_delay || runtime.locked_player!=2 || runtime.aim!=Point{})throw std::invalid_argument("invalid ready boss state");
        } else {
            if(!next.boss_delay || next.boss_delay>(runtime.stage==ArenaBossStage::windup?phase.windup:phase.recovery)
                || runtime.locked_player>1 || (next.clear_tick || next.lost))throw std::invalid_argument("invalid active boss stage");
            if(runtime.aim[0]<-4096*unit || runtime.aim[0]>4096*unit || runtime.aim[2]<-4096*unit || runtime.aim[2]>4096*unit
                || runtime.aim[1]<-2048*unit || runtime.aim[1]>0)throw std::invalid_argument("boss aim outside arena");
        }
    }
    if(next.boss_health>maximum || next.boss_delay>(next.boss_program?120:20) || next.boss_target>1
        || (next.boss_health==0)!=(next.clear_tick!=0) || next.clear_tick>next.flight.ticks
        || (next.lost && next.clear_tick)) throw std::invalid_argument("invalid arena boss state");
    unsigned total_maximum=maximum,remaining=next.boss_health;
    const auto parts=next.boss_program?next.boss_program->weak_points.size():0;
    for(unsigned i=0;i<next.weak_point_health.size();++i) {
        const auto limit=i<parts?next.boss_program->weak_points[i].health:0;
        if(next.weak_point_health[i]>limit || (next.clear_tick && next.weak_point_health[i]))
            throw std::invalid_argument("invalid boss weak point health");
        total_maximum+=limit;remaining+=next.weak_point_health[i];
    }
    if(next.damage_dealt[0]>total_maximum || next.damage_dealt[1]>total_maximum
        || next.damage_dealt[0]+next.damage_dealt[1]!=total_maximum-remaining
        || next.lost!=(!next.clear_tick && !next.health[0] && !next.health[1]
            && !next.respawn[0] && !next.respawn[1]))
        throw std::invalid_argument("inconsistent arena outcome or damage accounting");
    for(unsigned p=0;p<2;++p) {
        const auto& lock=next.locks[p];
        if(lock.charge>arena_lock_ticks || (!lock.target && lock.charge) || (lock.target &&
            (!next.lock_on || !next.health[p] || next.clear_tick || next.lost || !lock_available(next,lock.target))))
            throw std::invalid_argument("invalid arena lock state");
        if(next.health[p]>100 || next.reserves[p]>2 || next.invulnerability[p]>10
            || next.respawn[p]>60 || next.fire_delay[p]>4
            || (next.health[p]>0)!=next.flight.pilots[p].active
            || (next.health[p] && next.respawn[p]) || next.damage_received[p]>300
            || next.shots_fired[p]>next.flight.ticks
            || (!next.health[p] && !next.respawn[p] && next.reserves[p]))
            throw std::invalid_argument("invalid arena pilot state");
    }
    for(const auto& shot:next.shots) {
        if(shot.lock_target && (!next.lock_on || shot.owner>1 || !shot.life || !lock_point(next,shot.lock_target,false)))
            throw std::invalid_argument("invalid guided arena shot");
        if(shot.owner>2 || shot.life>60 || ((next.clear_tick || next.lost) && shot.life))
            throw std::invalid_argument("invalid arena shot state");
        for(unsigned i=0;i<3;++i)
            if(shot.position[i]<-16384*unit || shot.position[i]>16384*unit
                || shot.velocity[i]<-128*unit || shot.velocity[i]>128*unit)
                throw std::invalid_argument("arena shot outside simulation bounds");
        if(shot.life && !next.flight.interior.solids.empty()
            && next.flight.interior.sweep(shot.position,shot.position,{},ArenaContactMode::enter))
            throw std::invalid_argument("active arena shot embedded in interior");
    }
    mechs_=std::move(mech_replacement);flight_=replacement;state_=next;state_.flight=flight_.state();motions_=flight_.motions();
}
void ArenaCombat::sync_boss_phase() {
    const auto phase=state_.boss_program->phase_at(state_.boss_health);
    if(phase!=state_.boss_runtime.phase || state_.clear_tick || state_.lost) {
        state_.boss_runtime={};state_.boss_runtime.phase=static_cast<std::uint8_t>(phase);state_.boss_delay=0;
    }
}
void ArenaCombat::tick_boss_program(const Point& boss) {
    auto& runtime=state_.boss_runtime;const auto& phase=state_.boss_program->phases[runtime.phase];
    if(runtime.stage==ArenaBossStage::windup) {
        if(--state_.boss_delay)return;
        const int half=phase.shots/2;
        for(int spread=-half;spread<=half;++spread) {
            auto point=runtime.aim;point[0]+=spread*phase.spread*unit;
            spawn({boss,aim(boss,point,phase.speed),60,2});
        }
        runtime.stage=ArenaBossStage::recovery;state_.boss_delay=phase.recovery;return;
    }
    if(runtime.stage==ArenaBossStage::recovery && --state_.boss_delay)return;
    runtime.stage=ArenaBossStage::ready;runtime.locked_player=2;runtime.aim={};
    auto target=state_.boss_target;if(!state_.health[target])target^=1;
    if(!state_.health[target])return;
    state_.boss_target=static_cast<std::uint8_t>(target^1);
    runtime.locked_player=target;runtime.aim=combat_target(state_.flight,mechs_,target);
    runtime.stage=ArenaBossStage::windup;state_.boss_delay=phase.windup;
}
void ArenaCombat::tick(const std::array<AllRangeControls,2>& controls,
    const std::array<bool,2>& firing,const TrigTables& trig,bool paused,const std::array<std::uint32_t,2>& dock_targets,const std::array<ArenaTurretControls,2>& turret) {
    if(paused) return;
    const auto previous=state_.flight;
    const auto boss_from=arena_boss_position(previous.terrain,state_.boss_program,previous.ticks);
    const bool moving=state_.boss_program && state_.boss_program->patrol;
    const bool terrain=!previous.terrain.flat();
    std::vector<DockPoint> prior_bodies;
    auto flight_controls=controls;
    if(mechs_) {
        prior_bodies=mechs_->world().body_positions();auto free=state_.flight;
        for(unsigned p=0;p<2;++p) {
            flight_controls[p].transform=false;
            if(mechs_->world().ownership().cores[p].body || !controls[p].connected)free.pilots[p].active=false;
        }
        flight_.restore(free);
    }
    flight_.tick(flight_controls,trig);state_.flight=flight_.state();
    auto motions=flight_.motions();
    if(mechs_) {
        mechs_->tick(controls,{state_.flight.pilots[0].position,state_.flight.pilots[1].position},dock_targets,trig,turret);
        const auto& world=mechs_->world();
        for(unsigned p=0;p<2;++p) {
            auto& pilot=state_.flight.pilots[p];const auto body=world.ownership().cores[p].body;
            pilot.active=state_.health[p]!=0;pilot.position=world.cores()[p];
            if(body) {
                const auto i=std::find_if(world.sites().begin(),world.sites().end(),[&](const auto& site){return site.body.id==body;})-world.sites().begin();
                const auto drive=mechs_->drive(static_cast<unsigned>(i));pilot.yaw=drive.aim_yaw;pilot.pitch=drive.pitch;pilot.bank=0;
            }
            // A socket/core pose is still an Arwing pose; mech drive speed is
            // stored separately and never disguised as a legacy folding walker.
            if(pilot.position!=motions[p].position || body) {
                motions[p]={};motions[p].position=pilot.position;motions[p].path[0]=pilot.position;motions[p].path_size=1;
            }
        }
        sync_mechs();flight_.restore(state_.flight);
    }
    const auto boss=arena_boss_position(state_.flight.terrain,state_.boss_program,state_.flight.ticks);
    Point boss_velocity{};
    for(unsigned axis=0;axis<3;++axis)boss_velocity[axis]=boss[axis]-boss_from[axis];
    if(state_.clear_tick || state_.lost) {motions_=motions;return;}
    for(unsigned p=0;p<2;++p) {
        if(state_.invulnerability[p]) --state_.invulnerability[p];
        if(state_.fire_delay[p]) --state_.fire_delay[p];
        if(state_.respawn[p] && --state_.respawn[p]==0) {
            auto spawn=Point{p?192*unit:-192*unit,-256*unit,-1400*unit};
            spawn[1]+=state_.flight.terrain.surface_y(spawn[0],spawn[2]);
            if(mechs_ && !mechs_->revive_core(p,spawn)){state_.respawn[p]=1;continue;}
            auto& pilot=state_.flight.pilots[p];const auto ship=pilot.ship;pilot=AllRangePilot{};
            pilot.ship=ship;pilot.speed=handling(ship).cruise*unit;
            pilot.position={p?192*unit:-192*unit,-256*unit,-1400*unit};
            pilot.position[1]+=state_.flight.terrain.surface_y(pilot.position[0],pilot.position[2]);
            state_.health[p]=100;state_.invulnerability[p]=10;
            motions[p]={};motions[p].position=pilot.position;
            motions[p].path[0]=pilot.position;motions[p].path_size=1;
        }
        acquire_lock(state_,p,controls[p],trig);
        const bool locking=state_.lock_on && controls[p].lock;
        if(state_.health[p] && controls[p].connected && firing[p] && !state_.fire_delay[p]
            && (!locking || state_.locks[p].charge==arena_lock_ticks)) {
            const auto& pilot=state_.flight.pilots[p];
            const auto pitch=static_cast<std::uint16_t>(pilot.pitch);
            const auto horizontal=std::int64_t{100*unit}*trig.cos_q15(pitch)/32768;
            Point velocity{static_cast<std::int32_t>(horizontal*trig.sin_q15(pilot.yaw)/32768),
                static_cast<std::int32_t>(std::int64_t{100*unit}*trig.sin_q15(pitch)/32768),
                static_cast<std::int32_t>(horizontal*trig.cos_q15(pilot.yaw)/32768)};
            const auto target=locking?state_.locks[p].target:std::uint8_t{};
            auto muzzle=pilot.position;
            if(mechs_) {
                const auto& world=mechs_->world();
                for(unsigned i=0;i<world.sites().size();++i) {
                    const auto& site=world.sites()[i];
                    if(site.body.kind!=DockBodyKind::tank || world.ownership().cores[p].body!=site.body.id)continue;
                    muzzle=world.body_positions()[i];
                    const auto length=std::int64_t{30*unit}*std::min(site.half_extent[0],site.half_extent[2])/48;
                    const auto reach=length*trig.cos_q15(pitch)/32768;
                    muzzle[0]+=static_cast<int>(reach*trig.sin_q15(pilot.yaw)/32768);
                    muzzle[2]+=static_cast<int>(reach*trig.cos_q15(pilot.yaw)/32768);
                    muzzle[1]+=static_cast<int>((-8*std::int64_t{unit}+30*std::int64_t{unit}*trig.sin_q15(pitch)/32768)*site.half_extent[1]/32);
                }
            }
            if(target)velocity=aim(muzzle,*lock_point(state_,target),100);
            if(spawn({muzzle,velocity,40,static_cast<std::uint8_t>(p),target})) {
                state_.fire_delay[p]=4;++state_.shots_fired[p];
                if(target)state_.locks[p].charge=0;
            }
        }
    }
    if(state_.boss_program)tick_boss_program(boss);
    else {
    if(state_.boss_delay) --state_.boss_delay;
    if(!state_.boss_delay) {
        auto target=state_.boss_target;state_.boss_target^=1;
        if(!state_.health[target]) target^=1;
        if(state_.health[target]) {
            const bool second_phase=state_.boss_health<=120;
            for(int spread=second_phase?-1:0;spread<=(second_phase?1:0);++spread) {
                auto point=combat_target(state_.flight,mechs_,target);point[0]+=spread*128*unit;
                spawn({boss,aim(boss,point,40),60,2});
            }
            state_.boss_delay=second_phase?12:20;
        }
    }
    }
    bool phase_changed=false;
    for(auto& shot:state_.shots) if(shot.life) {
        const auto from=shot.position;
        if(shot.lock_target)if(const auto target=lock_point(state_,shot.lock_target)) {
            const auto wanted=aim(from,*target,100);
            for(unsigned a=0;a<3;++a)shot.velocity[a]+=std::clamp(wanted[a]-shot.velocity[a],-8*unit,8*unit);
            shot.velocity=aim({},shot.velocity,100);
        }
        for(unsigned i=0;i<3;++i) shot.position[i]+=shot.velocity[i];
        const auto ground=(terrain || (mechs_ && mechs_->has_tanks()))?state_.flight.terrain.shot_contact(from,shot.position):std::nullopt;
        const auto wall=state_.flight.interior.solids.empty()?std::nullopt:
            state_.flight.interior.sweep(from,shot.position);
        std::optional<ArenaSolidContact> hull;
        unsigned hull_index=0;
        if(mechs_) {
            const auto& world=mechs_->world();
            for(unsigned i=0;i<world.sites().size();++i) {
                const auto& site=world.sites()[i];ArenaSolid box;box.id=1;
                Point relative_from{},relative_to{};
                for(unsigned a=0;a<3;++a) {
                    box.minimum[a]=-site.half_extent[a];box.maximum[a]=site.half_extent[a];
                    relative_from[a]=from[a]-prior_bodies[i][a];relative_to[a]=shot.position[a]-world.body_positions()[i][a];
                }
                // The barrel is inside the conservative tank envelope. Permit
                // its owner's outward shot to leave, but still test walls and
                // other bodies, and later shots approaching from outside.
                if(site.body.kind==DockBodyKind::tank && shot.owner<2 && world.ownership().cores[shot.owner].body==site.body.id) {
                    bool inside=true;std::int64_t outward=0;
                    for(unsigned a=0;a<3;++a){inside&=relative_from[a]>=box.minimum[a]*unit && relative_from[a]<=box.maximum[a]*unit;outward+=std::int64_t{relative_from[a]}*shot.velocity[a];}
                    if(inside && outward>=0)continue;
                }
                // Far-away valid saved shots need not enter the bounded local
                // query. This also rejects most hulls before the exact sweep.
                bool outside=false;
                for(unsigned a=0;a<3;++a)outside|=(relative_from[a]<box.minimum[a]*unit && relative_to[a]<box.minimum[a]*unit)
                    || (relative_from[a]>box.maximum[a]*unit && relative_to[a]>box.maximum[a]*unit);
                if(outside)continue;
                const auto contact=ArenaInterior{{box}}.sweep(relative_from,relative_to);
                if(contact && (!hull || contact->numerator*hull->denominator<hull->numerator*contact->denominator)) {hull=contact;hull_index=i;}
            }
        }
        std::int64_t stop_n=1,stop_d=1;
        if(ground) {shot.position=ground->position;stop_n=ground->numerator;stop_d=ground->denominator;}
        if(wall && (!ground || wall->numerator*stop_d<=stop_n*wall->denominator)) {
            shot.position=wall->position;stop_n=wall->numerator;stop_d=wall->denominator;
        }
        bool hit_hull=hull && hull->numerator*stop_d<stop_n*hull->denominator;
        if(hull && hull->numerator*stop_d==stop_n*hull->denominator && !ground && !wall)hit_hull=true;
        if(hit_hull) {
            stop_n=hull->numerator;stop_d=hull->denominator;
            for(unsigned a=0;a<3;++a)shot.position[a]=from[a]+static_cast<int>(std::int64_t{shot.velocity[a]}*stop_n/stop_d);
        }
        // Terrain plane fractions share a factor of at least 256. Reduce
        // before combining them with Q8 path lengths in moving-body queries.
        const auto divisor=std::gcd(stop_n,stop_d);stop_n/=divisor;stop_d/=divisor;
        --shot.life;
        bool hit_boss=false;
        if(shot.owner<2 && state_.boss_health) {
            if(moving) {
                Point relative_from{},relative_to{};
                for(unsigned axis=0;axis<3;++axis) {
                    relative_from[axis]=from[axis]-boss_from[axis];
                    relative_to[axis]=shot.position[axis]-boss_from[axis]
                        -static_cast<int>(std::int64_t{boss_velocity[axis]}*stop_n/stop_d);
                }
                hit_boss=touches(relative_from,relative_to,{},120);
            } else hit_boss=touches(from,shot.position,boss,120);
        }
        int hit_part=-1;
        if(shot.owner<2 && state_.boss_program && !state_.boss_program->weak_points.empty()) {
            Point relative_from{},relative_to{},delta{};
            std::int64_t length{};
            for(unsigned axis=0;axis<3;++axis) {
                relative_from[axis]=from[axis]-boss_from[axis];
                relative_to[axis]=shot.position[axis]-boss_from[axis]-static_cast<int>(std::int64_t{boss_velocity[axis]}*stop_n/stop_d);
                delta[axis]=relative_to[axis]-relative_from[axis];length+=std::int64_t{delta[axis]}*delta[axis];
            }
            const auto projection=[&](const Point& center) {
                std::int64_t value{};for(unsigned a=0;a<3;++a)value+=std::int64_t{center[a]-relative_from[a]}*delta[a];
                return std::clamp<std::int64_t>(value,0,length);
            };
            auto nearest=hit_boss?projection({}):length+1;
            // Validated spheres never overlap. Their projected closest points
            // therefore order their disjoint contact intervals along this ray.
            for(unsigned i=0;i<state_.boss_program->weak_points.size();++i)if(state_.weak_point_health[i]) {
                const auto& part=state_.boss_program->weak_points[i];
                const auto center=arena_weak_point_position({},part);const auto at=projection(center);
                if(at<nearest && touches(relative_from,relative_to,center,part.radius)) {nearest=at;hit_part=static_cast<int>(i);}
            }
        }
        bool hit_core=false;
        if(hit_part>=0) {
            const auto damage=std::min<unsigned>(shot.lock_target?30:10,state_.weak_point_health[hit_part]);
            state_.weak_point_health[hit_part]-=static_cast<std::uint16_t>(damage);
            state_.damage_dealt[shot.owner]+=damage;shot.life=0;
        } else if(hit_boss) {
            const bool vulnerable=!phase_changed && std::none_of(state_.weak_point_health.begin(),state_.weak_point_health.end(),[](auto hp){return hp!=0;}) && (!state_.boss_program || !state_.boss_program->phases[state_.boss_runtime.phase].recovery_only
                || state_.boss_runtime.stage==ArenaBossStage::recovery);
            auto damage=vulnerable?std::min<unsigned>(shot.lock_target?30:10,state_.boss_health):0;
            if(state_.boss_program && state_.boss_runtime.phase+1<state_.boss_program->phases.size())
                damage=std::min<unsigned>(damage,state_.boss_health-state_.boss_program->phases[state_.boss_runtime.phase+1].health);
            state_.boss_health-=static_cast<std::uint16_t>(damage);
            state_.damage_dealt[shot.owner]+=damage;shot.life=0;
            if(state_.boss_program && state_.boss_program->phase_at(state_.boss_health)!=state_.boss_runtime.phase) {
                sync_boss_phase();phase_changed=true;
            }
            if(!state_.boss_health) {state_.clear_tick=state_.flight.ticks;break;}
        } else if(shot.owner==2) {
            for(unsigned p=0;p<2;++p) if(state_.health[p]) {
                // Relative sweep includes the pilot's motion during this tick.
                Point relative_from{},relative_to{};
                for(unsigned i=0;i<3;++i) {
                    relative_from[i]=from[i]-(previous.pilots[p].active
                        ?previous.pilots[p].position[i]:state_.flight.pilots[p].position[i]);
                    const auto start=previous.pilots[p].active?previous.pilots[p].position[i]:state_.flight.pilots[p].position[i];
                    const auto finish=state_.flight.pilots[p].position[i];
                    const auto at_contact=start+std::int64_t{finish-start}*stop_n/stop_d;
                    relative_to[i]=shot.position[i]-static_cast<std::int32_t>(at_contact);
                }
                const bool hit=state_.flight.interior.solids.empty()?touches(relative_from,relative_to,{0,0,0},24):
                    touches_motion(from,shot.velocity,previous.pilots[p].active?previous.pilots[p].position:
                        state_.flight.pilots[p].position,motions[p],stop_n,stop_d);
                if(hit) {hurt(p,12);shot.life=0;hit_core=true;break;}
            }
        }
        if(hit_hull && !hit_core && !hit_boss && hit_part<0) {
            if(shot.owner==2)mechs_->damage_body(mechs_->world().sites()[hull_index].body.id,12);
            shot.life=0;
        }
        if(ground || wall)shot.life=0;
        for(auto& coordinate:shot.position) if(coordinate<-16384*unit || coordinate>16384*unit) {
            shot.life=0;coordinate=std::clamp(coordinate,-16384*unit,16384*unit);
        }
    }
    if(state_.clear_tick) for(auto& shot:state_.shots) shot.life=0;
    else for(unsigned p=0;p<2;++p) if(state_.health[p]) {
        if(moving) {
            const auto from=previous.pilots[p].active?previous.pilots[p].position:state_.flight.pilots[p].position;
            if(touches_motion(boss_from,boss_velocity,from,motions[p],1,1,144))hurt(p,20);
        } else if(state_.flight.interior.solids.empty()) {
            if(touches(previous.pilots[p].position,state_.flight.pilots[p].position,boss,144))hurt(p,20);
        } else {
            auto from=previous.pilots[p].active?previous.pilots[p].position:state_.flight.pilots[p].position;
            for(unsigned s=0;s<motions[p].path_size;++s) {
                if(touches(from,motions[p].path[s],boss,144)) {hurt(p,20);break;}
                from=motions[p].path[s];
            }
        }
    }
    if(!state_.clear_tick && state_.boss_program)for(unsigned i=0;i<state_.boss_program->weak_points.size();++i)if(state_.weak_point_health[i]) {
        const auto& part=state_.boss_program->weak_points[i];const auto start=arena_weak_point_position(boss_from,part);
        for(unsigned p=0;p<2;++p)if(state_.health[p]) {
            const auto from=previous.pilots[p].active?previous.pilots[p].position:state_.flight.pilots[p].position;
            if(touches_motion(start,boss_velocity,from,motions[p],1,1,part.radius+24))hurt(p,20);
        }
    }
    state_.lost=!state_.clear_tick && !state_.health[0] && !state_.health[1]
        && !state_.respawn[0] && !state_.respawn[1];
    if(state_.lost) for(auto& shot:state_.shots) shot.life=0;
    for(auto& shot:state_.shots)if(!shot.life)shot.lock_target=0;
    for(unsigned p=0;p<2;++p)if(state_.clear_tick || state_.lost || !state_.health[p] || !lock_available(state_,state_.locks[p].target))state_.locks[p]={};
    if(state_.boss_program)sync_boss_phase();
    sync_mechs();flight_.restore(state_.flight);motions_=motions;
}
} // namespace starfox::simulation
