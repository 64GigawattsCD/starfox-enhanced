#include "starfox/simulation/arena_combat.hpp"
#include "starfox/simulation/arena_room.hpp"
#include "starfox/timing/fixed_step.hpp"
#include <cmath>
#include <algorithm>
#include <iostream>
#include <numbers>
#include <stdexcept>
using namespace starfox::simulation;
namespace {
void check(bool value,const char* message) {if(!value) throw std::runtime_error(message);}
TrigTables trig_fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i) {
        const auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));
        bytes[512+i*2]=static_cast<std::uint8_t>(bits);bytes[513+i*2]=static_cast<std::uint8_t>(bits>>8);
    }
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},
        starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}
void fight(ArenaCombat& game,const TrigTables& trig) {
    std::array<AllRangeControls,2> controls{};controls[0].brake=true;
    game.tick(controls,{true,true},trig);
}
void lock_checks(const TrigTables& trig) {
    ArenaCombat game({}, {},shield_sentry_program(),{},true);
    std::array<AllRangeControls,2> controls{};
    for(auto& c:controls){c.lock=true;c.transform=true;c.brake=true;}
    for(unsigned i=0;i<9;++i)game.tick(controls,{},trig);
    check(game.state().locks==std::array<ArenaLockState,2>{{{2,9},{3,9}}},"pilots did not independently acquire nearest shields");
    const auto frozen=game.state();game.tick(controls,{true,true},trig,true);check(game.state()==frozen,"pause advanced targeting");
    controls[0].lock=false;game.tick(controls,{},trig);
    check(game.state().locks[0]==ArenaLockState{} && game.state().locks[1].charge==10,"releasing one lock affected the other");
    controls[0].lock=true;game.tick(controls,{false,true},trig);
    check(game.state().locks[0].charge==1 && game.state().locks[1].charge==0,"guided fire did not consume only its owner's charge");
    check(std::any_of(game.state().shots.begin(),game.state().shots.end(),[](const auto& s){return s.life && s.owner==1 && s.lock_target==3;}),"guided projectile missing target ownership");
    ArenaCombat resumed;resumed.restore(game.state());
    for(unsigned i=0;i<400 && !game.state().clear_tick;++i){game.tick(controls,{true,true},trig);resumed.tick(controls,{true,true},trig);check(game.state()==resumed.state(),"lock-on restored continuation diverged");}
    check(game.state().clear_tick && game.state().damage_dealt[0] && game.state().damage_dealt[1],"guided co-op did not clear shield boss");
    check(game.state().locks==std::array<ArenaLockState,2>{},"terminal encounter retained targeting");
    ArenaInterior wall{{{1,{-100,-600,-1000},{100,0,-980}}}};
    ArenaCombat obstructed({},wall,{}, {},true);obstructed.tick(controls,{},trig);
    check(obstructed.state().locks==std::array<ArenaLockState,2>{},"lock acquired through interior wall");
    ArenaCombat facing({}, {},{}, {},true);auto initial=facing.state();
    for(auto& p:initial.flight.pilots)p.yaw=32768;
    facing.restore(initial);for(auto& c:controls)c.transform=false;facing.tick(controls,{},trig);
    check(facing.state().locks==std::array<ArenaLockState,2>{},"lock acquired behind pilots");
    initial=facing.state();for(auto& p:initial.flight.pilots){p.yaw=0;p.position[2]=-3500*256;}
    facing.restore(initial);facing.tick(controls,{},trig);check(facing.state().locks==std::array<ArenaLockState,2>{},"lock exceeded acquisition range");
    ArenaCombat disconnected({}, {},{}, {},true);controls[0].connected=false;disconnected.tick(controls,{},trig);
    check(!disconnected.state().locks[0].target && disconnected.state().locks[1].target,"disconnected targeting affected other pilot");
    auto invalid=disconnected.state();invalid.locks[1].charge=11;bool rejected=false;
    try{disconnected.restore(invalid);}catch(const std::invalid_argument&){rejected=true;}
    check(rejected && disconnected.state()!=invalid,"invalid targeting restore changed live state");
    ArenaCombat moving({}, {},patrol_sentry_program(),{},true);auto moving_state=moving.state();
    moving_state.flight.ticks=30;
    moving_state.shots[0]={{0,-256*256,-800*256},{0,0,100*256},20,0,1};
    moving.restore(moving_state);moving.tick({}, {},trig);
    check(moving.state().shots[0].life && moving.state().shots[0].velocity[0]>0,"guided shot did not steer toward moving boss");
    ArenaTerrain ridge;for(unsigned x=0;x<9;++x)ridge.elevations[3*9+x]=512;
    ArenaCombat terrain_blocked(ridge,{}, {},{},true);auto low=terrain_blocked.state();
    for(auto& p:low.flight.pilots){p.position[2]=-1800*256;p.position[1]=-256*256;}
    terrain_blocked.restore(low);for(auto& c:controls){c.connected=true;c.brake=true;}
    terrain_blocked.tick(controls,{},trig);
    check(terrain_blocked.state().locks==std::array<ArenaLockState,2>{},"lock acquired through terrain ridge");
}
ArenaShot lethal(const AllRangePilot& pilot) {
    auto position=pilot.position;position[2]+=100*256;
    return {position,{0,0,-100*256},10,2};
}


void weak_point_checks(const TrigTables& trig) {
    const auto rejects=[](auto action){bool bad=false;try{action();}catch(const std::invalid_argument&){bad=true;}check(bad,"invalid weak point accepted");};
    auto program=shield_sentry_program();program.validate();
    for(unsigned kind=0;kind<7;++kind) {
        auto bad=program;
        if(kind==0)bad.weak_points[0].health=0;
        if(kind==1)bad.weak_points[0].radius=97;
        if(kind==2)bad.weak_points[0].offset[0]=513;
        if(kind==3)bad.weak_points[0].offset={};
        if(kind==4)bad.weak_points[0].id=bad.weak_points[1].id;
        if(kind==5)bad.weak_points[0].offset=bad.weak_points[1].offset;
        if(kind==6)bad.weak_points.resize(5);
        rejects([&]{bad.validate();});
    }
    for(auto& phase:program.phases)phase.recovery_only=false;
    ArenaCombat game({}, {},program);auto initial=game.state();
    auto state=initial;state.shots[0]={ArenaCombat::boss_position,{},5,0};game.restore(state);game.tick({}, {},trig);
    check(game.state().boss_health==360 && !game.state().shots[0].life,"guarded core accepted a hit");
    state=initial;
    for(unsigned i=0;i<2;++i)state.shots[i]={arena_weak_point_position(ArenaCombat::boss_position,program.weak_points[i]),{},5,static_cast<std::uint8_t>(i)};
    game.restore(state);game.tick({}, {},trig);
    check(game.state().weak_point_health==std::array<std::uint16_t,4>{30,30,0,0}
        && game.state().damage_dealt==std::array<std::uint32_t,2>{10,10},"independent parts lost owner damage");
    for(unsigned tick=0;tick<3;++tick) {
        state=game.state();for(unsigned i=0;i<2;++i)state.shots[i]={arena_weak_point_position(ArenaCombat::boss_position,program.weak_points[i]),{},5,static_cast<std::uint8_t>(i)};
        game.restore(state);game.tick({}, {},trig);
    }
    state=game.state();state.shots[0]={ArenaCombat::boss_position,{},5,1};game.restore(state);game.tick({}, {},trig);
    check(game.state().boss_health==350 && game.state().damage_dealt[1]==50,"destroyed shields did not expose core");
    auto invalid=game.state();invalid.weak_point_health[2]=1;rejects([&]{game.restore(invalid);});
    check(game.state().boss_health==350,"failed restore changed encounter");
    auto ray=program;ray.weak_points[0].offset={0,0,-200};ray.weak_points[1].offset={0,0,-300};
    ArenaCombat ordered({}, {},ray);state=ordered.state();state.shots[0]={{0,-256*256,-310*256},{0,0,128*256},5,1};
    ordered.restore(state);ordered.tick({}, {},trig);
    check(ordered.state().weak_point_health[0]==40 && ordered.state().weak_point_health[1]==30,"shot hit storage order instead of nearest part");
    ArenaInterior obstructed{{{1,{-60,-280,-244},{-52,-270,-236}}}};
    rejects([&]{ArenaCombat blocked({},obstructed,program);});
    auto buried=program;buried.weak_points[0].offset={-56,300,-240};
    rejects([&]{ArenaCombat blocked({}, {},buried);});
    ArenaTerrain peak;peak.elevations[40]=512;
    auto ridge=program;ridge.weak_points={{1,40,40,{16,228,16}}};
    rejects([&]{ArenaCombat blocked(peak,{},ridge);});
    check(arena_terrain_ceiling(peak,-24*256,56*256,-24*256,56*256)==-512*256,"terrain peak between samples was missed");
    ArenaCombat clear({}, {},shield_sentry_program());
    for(unsigned tick=0;tick<600 && !clear.state().clear_tick && !clear.state().lost;++tick) {
        std::array<AllRangeControls,2> input{};
        for(unsigned p=0;p<2;++p){input[p].transform=tick==0;input[p].brake=tick>=15;input[p].pitch=tick>=15 && tick<23+p?-1:0;}
        clear.tick(input,{tick>=26,tick>=26},trig);

    }
    check(clear.state().clear_tick && clear.state().damage_dealt[0] && clear.state().damage_dealt[1],"two walkers did not clear shield encounter");
    std::cout<<"shield boss clear="<<clear.state().clear_tick<<" damage="<<clear.state().damage_dealt[0]<<','<<clear.state().damage_dealt[1]<<'\n';
}

void patrol_checks(const TrigTables& trig) {
    auto preset=patrol_sentry_program();const auto path=*preset.patrol;
    check(path.offset_q8(0)==0 && path.offset_q8(30)==96*256 && path.offset_q8(60)==0
        && path.offset_q8(90)==-96*256 && path.offset_q8(120)==0,"patrol turning points wrong");
    check(path.offset_q8(UINT64_MAX)==path.offset_q8(UINT64_MAX%120),"patrol counter overflow");
    const auto rejects=[](auto action){bool bad=false;try{action();}catch(const std::invalid_argument&){bad=true;}check(bad,"invalid patrol accepted");};
    for(const auto bad:std::array<ArenaBossPatrol,6>{{{0,120},{513,120},{96,0},{96,31},{96,1028},{96,121}}})rejects([&]{bad.validate();});
    ArenaInterior blocked{{{1,{200,-300,-20},{220,-200,20}}}};
    validate_arena_sentry_layout(blocked,{});
    rejects([&]{ArenaCombat invalid({},blocked,preset);});
    preset.phases={ArenaBossPhase{1,100,16,20,32,0,1,false}};preset.patrol=ArenaBossPatrol{256,32};
    ArenaCombat moving({}, {},preset);auto state=moving.state();
    // Boss sweeps from X=0 to 32: stationary projectile at X=140 is hit only by motion.
    state.shots[0]={{140*256,-256*256,0},{},5,0};moving.restore(state);moving.tick({}, {},trig);
    check(moving.state().boss_health==90,"moving boss swept past player projectile");
    state.shots[0].position[0]=-121*256;moving.restore(state);moving.tick({}, {},trig);
    check(moving.state().boss_health==100 && moving.state().shots[0].life,"receding boss registered false hit");
    state.shots={};state.flight.pilots[0].position={160*256,-256*256,0};
    moving.restore(state);moving.tick({}, {},trig);
    check(moving.state().health[0]==80,"moving boss body missed approaching pilot");
    const auto frozen=moving.state();moving.tick({}, {},trig,true);
    check(moving.state()==frozen,"paused patrol advanced");
}

void authored_boss_checks(const TrigTables& trig) {
    const auto rejects=[](auto action) {bool bad=false;try{action();}catch(const std::invalid_argument&){bad=true;}check(bad,"invalid boss program accepted");};
    const auto preset=pulse_sentry_program();preset.validate();
    for(unsigned kind=0;kind<10;++kind) {
        auto bad=preset;
        if(kind==0)bad.phases.clear();
        if(kind==1)bad.phases.resize(9);
        if(kind==2)bad.phases[1].id=bad.phases[0].id;
        if(kind==3)bad.phases[1].health=bad.phases[0].health;
        if(kind==4)bad.phases[0].windup=0;
        if(kind==5)bad.phases[0].recovery=121;
        if(kind==6)bad.phases[0].speed=129;
        if(kind==7)bad.phases[0].shots=2;
        if(kind==8)bad.phases[0].spread=1;
        if(kind==9)bad.phases[0].health=4097;
        rejects([&]{ArenaCombat invalid({}, {},bad);});
    }
    auto edited=preset;edited.phases[0].windup++;
    check(arena_boss_replay_identity(edited)!=arena_boss_replay_identity(preset),"program change did not invalidate input identity");
    ArenaBossProgram short_program{{{1,60,3,4,32,0,1,true},{2,40,2,4,40,64,3,true},{3,20,1,4,48,64,5,true}}};
    ArenaCombat game({}, {},short_program);game.tick({}, {},trig);
    auto charge=game.state();const auto locked=charge.boss_runtime.aim;
    check(charge.boss_runtime.stage==ArenaBossStage::windup && charge.boss_runtime.locked_player==0 && charge.boss_delay==3,"first telegraph missing");
    game.tick({}, {},trig,true);check(game.state()==charge,"pause advanced boss telegraph");
    for(unsigned i=0;i<2;++i){game.tick({}, {},trig);check(game.state().boss_runtime.aim==locked,"windup tracked moving target");}
    check(std::none_of(game.state().shots.begin(),game.state().shots.end(),[](const auto& shot){return shot.life;}),"shot fired before telegraph ended");
    game.tick({}, {},trig);
    check(game.state().boss_runtime.stage==ArenaBossStage::recovery && game.state().boss_delay==4
        && std::count_if(game.state().shots.begin(),game.state().shots.end(),[](const auto& shot){return shot.life && shot.owner==2;})==1,"telegraphed attack did not enter recovery");
    auto hit=game.state();hit.shots[10]={ArenaCombat::boss_position,{},5,0};hit.shots[11]={ArenaCombat::boss_position,{},5,1};
    game.restore(hit);game.tick({}, {},trig);
    check(game.state().boss_health==40 && game.state().boss_runtime.phase==1 && game.state().boss_runtime.stage==ArenaBossStage::ready,
        "threshold did not transition and reset attack state");
    hit=game.state();hit.shots[10]={ArenaCombat::boss_position,{},5,0};game.restore(hit);game.tick({}, {},trig);
    check(game.state().boss_health==40 && !game.state().shots[10].life,"shielded windup accepted damage or retained shot");
    auto bad=game.state();bad.boss_runtime.phase=7;rejects([&]{game.restore(bad);});
    bad=game.state();bad.boss_delay=121;rejects([&]{game.restore(bad);});
    bad=game.state();bad.boss_runtime.aim[0]=4097*256;rejects([&]{game.restore(bad);});
    auto fallback=ArenaCombat({}, {},short_program).state();fallback.health[0]=0;fallback.reserves[0]=0;fallback.flight.pilots[0].active=false;
    game.restore(fallback);game.tick({}, {},trig);check(game.state().boss_runtime.locked_player==1,"dead target did not fall back to live partner");
    for(unsigned shots:{1U,3U,5U}) {
        ArenaBossProgram fan{{{1,60,1,4,40,static_cast<std::uint16_t>(shots==1?0:64),static_cast<std::uint8_t>(shots),false}}};
        ArenaCombat attack({}, {},fan);attack.tick({}, {},trig);attack.tick({}, {},trig);
        check(std::count_if(attack.state().shots.begin(),attack.state().shots.end(),[](const auto& shot){return shot.life && shot.owner==2;})==shots,"fan count differs from authored phase");
    }
    ArenaBossProgram close_thresholds{{{1,30,3,4,32,0,1,false},{2,29,3,4,32,0,1,false},{3,28,3,4,32,0,1,false}}};
    ArenaCombat bounded({}, {},close_thresholds);auto clustered=bounded.state();
    for(unsigned i=0;i<8;++i)clustered.shots[i]={ArenaCombat::boss_position,{},5,static_cast<std::uint8_t>(i%2)};
    bounded.restore(clustered);bounded.tick({}, {},trig);
    check(bounded.state().boss_health==29 && bounded.state().boss_runtime.phase==1 && bounded.state().damage_dealt[0]==1
        && !bounded.state().damage_dealt[1],"clustered hits skipped or overran a phase threshold");
    clustered=bounded.state();clustered.shots[0]={ArenaCombat::boss_position,{},5,1};bounded.restore(clustered);bounded.tick({}, {},trig);
    check(bounded.state().boss_health==28 && bounded.state().boss_runtime.phase==2,"adjacent threshold was unreachable");
    ArenaCombat defeated({}, {},preset);auto final_life=defeated.state();
    for(unsigned p=0;p<2;++p){final_life.health[p]=12;final_life.reserves[p]=0;final_life.shots[p]=lethal(final_life.flight.pilots[p]);}
    defeated.restore(final_life);defeated.tick({}, {},trig);
    check(defeated.state().lost && defeated.state().boss_runtime.stage==ArenaBossStage::ready && !defeated.state().boss_delay,
        "programmed boss did not stop on team defeat");
    ArenaCombat clear({}, {},preset);std::array<bool,3> phases{};
    for(unsigned tick=0;tick<500;++tick) {
        std::array<AllRangeControls,2> controls{};
        for(unsigned p=0;p<2;++p){controls[p].transform=tick==0;controls[p].brake=tick>=15;controls[p].pitch=tick>=15 && tick<23+p?-1:0;}
        clear.tick(controls,{tick>=26,tick>=26},trig);phases[clear.state().boss_runtime.phase]=true;
        if(clear.state().clear_tick || clear.state().lost)break;
    }
    check(clear.state().clear_tick && clear.state().damage_dealt[0] && clear.state().damage_dealt[1]
        && phases[0] && phases[1] && phases[2],"two walkers did not clear all programmed phases");
    check(clear.state().boss_runtime.stage==ArenaBossStage::ready && !clear.state().boss_delay,"clear retained active windup");
    std::cout<<"programmed boss clear="<<clear.state().clear_tick<<" damage="<<clear.state().damage_dealt[0]<<','<<clear.state().damage_dealt[1]<<'\n';
}

void interior_collision(const TrigTables& trig) {
    const auto rejects=[](auto action) {bool bad=false;try{action();}catch(const std::invalid_argument&){bad=true;}
        check(bad,"obstructed interior combat accepted");};
    for(int x:{-48,48,-192,192}) {
        ArenaInterior blocked{{{1,{x-1,-300,-1401},{x+1,-200,-1399}}}};
        rejects([&]{ArenaCombat invalid({},blocked);});
    }
    ArenaInterior boss_wall{{{1,{-10,-300,-10},{10,-200,10}}}};
    rejects([&]{ArenaCombat invalid({},boss_wall);});
    ArenaInterior wall{{{9,{-256,-512,-300},{256,0,-299}}}};
    ArenaCombat shield({},wall);auto state=shield.state();
    state.flight.pilots[0].position={0,-256*256,-200*256};
    state.shots[0]={{0,-256*256,-350*256},{0,0,128*256},10,2};
    shield.restore(state);shield.tick({}, {},trig);
    check(shield.state().health[0]==100 && !shield.state().shots[0].life
        && shield.state().shots[0].position[2]==-300*256,"thin wall did not shield pilot");
    state=shield.state();state.flight.pilots[0].position={0,-256*256,-400*256};
    state.shots[0]={{0,-256*256,-450*256},{0,0,128*256},10,2};
    shield.restore(state);shield.tick({}, {},trig);
    check(shield.state().health[0]==88,"wall discarded pilot hit before contact");
    // Boss shots cannot damage the sentry through a wall; the clear lane still can.
    state=shield.state();state.shots={};
    state.flight.interior.solids[0].minimum[2]=-130;state.flight.interior.solids[0].maximum[2]=-129;
    state.shots[0]={{0,-256*256,-180*256},{0,0,128*256},10,0};
    shield.restore(state);shield.tick({}, {},trig);
    check(shield.state().boss_health==240 && !shield.state().shots[0].life,"pilot laser crossed wall");
    state=shield.state();state.shots[0]={{0,-256*256,-125*256},{0,0,128*256},10,1};
    shield.restore(state);shield.tick({}, {},trig);
    check(shield.state().boss_health==230 && shield.state().damage_dealt[1]==10,"clear shot lost damage ownership");
    auto invalid=shield.state();invalid.shots[0]={{0,-256*256,-130*256+128},{0,0,256},10,0};
    const auto before=shield.state();rejects([&]{shield.restore(invalid);});
    check(shield.state()==before,"invalid interior restore mutated encounter");
    // Terrain and wall ordering must select the earlier exact contact.
    ArenaTerrain plateau;plateau.elevations.fill(128);
    ArenaInterior floor{{{1,{500,-150,500},{700,-149,700}}}};
    ArenaCombat layered(plateau,floor);state=layered.state();
    state.shots[0]={{600*256,-200*256,600*256},{0,100*256,0},10,0};
    layered.restore(state);layered.tick({}, {},trig);
    check(layered.state().shots[0].position[1]==-150*256,"later ground replaced earlier wall");
    state=layered.state();state.flight.interior.solids[0].minimum[1]=-100;
    state.flight.interior.solids[0].maximum[1]=-99;
    state.shots[0]={{600*256,-200*256,600*256},{0,128*256,0},10,0};
    layered.restore(state);layered.tick({}, {},trig);
    check(layered.state().shots[0].position[1]==-128*256,"later wall replaced earlier ground");
    // Sample the resolved corner path independently for stationary hostile shots.
    // A direct old/new-position chord would select different edge cases here.
    ArenaInterior corner{{{1,{300,-512,-1000},{316,0,-300}}}};
    ArenaCombat turn({},corner);auto turning=turn.state();
    turning.flight.pilots[0].position={260*256,-256*256,-700*256};
    turning.flight.pilots[0].yaw=8192;turning.flight.pilots[0].speed=40*256;
    std::array<AllRangeControls,2> turning_input{};turning_input[0].boost=true;
    AllRangeFlight path;path.restore(turning.flight);path.tick(turning_input,trig);
    const auto motion=path.motions()[0];check(motion.path_size>1,"corner fixture did not slide");
    unsigned sampled{};
    for(int x=240;x<=296;x+=7)for(int z=-728;z<=-644;z+=7) {
        const std::array<int,3> point{x*256,-256*256,z*256};
        double nearest=1e30;auto from=turning.flight.pilots[0].position;
        for(unsigned s=0;s<motion.path_size;++s) {
            for(unsigned step=0;step<=128;++step) {
                double distance{};for(unsigned a=0;a<3;++a) {
                    const auto difference=from[a]+(motion.path[s][a]-from[a])*double(step)/128-point[a];
                    distance+=difference*difference;
                }
                nearest=std::min(nearest,std::sqrt(distance)/256);
            }
            from=motion.path[s];
        }
        if(std::abs(nearest-24)<1)continue;
        auto fixture=turning;fixture.shots[0]={point,{},10,2};
        turn.restore(fixture);turn.tick(turning_input,{},trig);
        check((turn.state().health[0]==88)==(nearest<24),"interior combat cut corner instead of following slide");
        ++sampled;
    }
    check(sampled>80,"insufficient corner collision samples");
    ArenaInterior rear_wall{{{1,{-512,-512,200},{512,0,216}}}};
    ArenaCombat reference({},rear_wall);
    for(unsigned tick=0;tick<200;++tick)fight(reference,trig);
    for(unsigned fps:{30,60,120,240}) {
        ArenaCombat replay({},rear_wall);starfox::timing::FixedStepClock clock;std::uint64_t last{};
        for(unsigned frame=1;frame<=fps*10;++frame) {
            const auto now=std::uint64_t{frame}*1000000000/fps;
            const auto batch=clock.advance(std::chrono::nanoseconds{now-last});last=now;
            for(unsigned step=0;step<batch.simulation_steps;++step)fight(replay,trig);
        }
        check(replay.state()==reference.state() && replay.state().clear_tick
            && replay.state().damage_dealt[0] && replay.state().damage_dealt[1],"FPS changed interior two-player clear");
        const auto paused=replay.state();replay.tick({}, {true,true},trig,true);
        check(paused==replay.state(),"pause changed interior combat");
    }
    // Independent lives use the same checked sites after either pilot dies.
    for(unsigned p=0;p<2;++p) {
        ArenaCombat life({},wall);auto wounded=life.state();
        wounded.health[p]=12;wounded.shots[0]=lethal(wounded.flight.pilots[p]);
        life.restore(wounded);life.tick({}, {},trig);
        check(life.state().respawn[p]==60 && life.state().health[1-p],"interior death removed partner");
        for(unsigned tick=0;tick<60;++tick)life.tick({}, {},trig);
        check(life.state().health[p]==100 && life.state().reserves[p]==1
            && life.state().flight.pilots[p].position[0]==(p?192:-192)*256
            && !wall.sweep(life.state().flight.pilots[p].position,life.state().flight.pilots[p].position,
                AllRangeFlight::body_half_extent,ArenaContactMode::enter),"interior respawn unsafe or changed slots");
    }
}

void training_room(const TrigTables& trig) {
    const auto room=training_interior();ArenaCombat game({},room);
    std::array<bool,2> entered{};
    for(unsigned tick=0;tick<240;++tick) {
        std::array<AllRangeControls,2> input{};std::array<bool,2> firing{};
        for(unsigned p=0;p<2;++p) {
            const unsigned start=15+p*4,stop=145+p*4;
            input[p].transform=tick==0;
            input[p].pitch=tick>=start && tick<stop+16?-1:0;
            input[p].brake=tick>=stop;firing[p]=tick>=stop+16;
        }
        game.tick(input,firing,trig);
        for(unsigned p=0;p<2;++p)if(game.state().flight.pilots[p].position[2]>-960*256) {
            entered[p]=true;check(game.state().flight.pilots[p].vehicle==ArenaVehicle::walker,"entrance did not require walker");
        }
    }
    check(entered[0] && entered[1] && game.state().clear_tick && game.state().damage_dealt[0]
        && game.state().damage_dealt[1] && game.state().health[0] && game.state().health[1],
        "two independent walkers did not enter and clear training room");
    ArenaCombat flight({},room);
    for(unsigned tick=0;tick<40;++tick)flight.tick({}, {},trig);
    for(const auto& pilot:flight.state().flight.pilots)check(pilot.position[2]<=-1024*256,"flight body passed low entrance");
    std::cout<<"training room clear_tick="<<game.state().clear_tick<<" damage="
        <<game.state().damage_dealt[0]<<','<<game.state().damage_dealt[1]<<'\n';
}

void terrain_collision(const TrigTables& trig) {
    ArenaTerrain ridge;for(unsigned x=0;x<9;++x)ridge.elevations[4*9+x]=512;
    const std::array<int,3> from{0,-500*256,-64*256},to{0,-500*256,64*256};
    check(from[1]<ridge.surface_y(from[0],from[2]) && to[1]<ridge.surface_y(to[0],to[2]),"ridge fixture endpoints not clear");
    const auto hit=ridge.shot_contact(from,to);
    check(hit && hit->position[2]==-24*256 && hit->position[1]==-500*256,"shot missed interior ridge or wrong first contact");
    const auto reverse=ridge.shot_contact(to,from);
    check(reverse && reverse->position[2]==24*256,"reversed shot lost first contact ordering");
    check(!ridge.shot_contact({0,-513*256,-64*256},{0,-513*256,64*256}),"shot above ridge hit terrain");
    check(ridge.shot_contact({0,-512*256,0},{0,-512*256,0}).has_value(),"stationary ground contact missed");
    check(!ridge.shot_contact({0,-513*256,0},{0,-513*256,0}),"stationary clear point hit ground");
    const auto falling=ridge.shot_contact({5000*256,-520*256,0},{5000*256,-400*256,0});
    check(falling && falling->position[1]==-512*256,"clamped border terrain was not solid");
    bool rejected=false;try {ridge.shot_contact({0,0,0},{129*256,0,0});}catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"unbounded terrain shot accepted");
    // Noncoplanar cells, both triangle halves, grid edges and border extension.
    // Compare exact first contact with a dense independent sampler; endpoint-only
    // checks would miss the ridge test above, and a rounded midpoint can pick
    // the wrong triangle near a diagonal.
    ArenaTerrain varied;for(unsigned i=0;i<81;++i)varied.elevations[i]=static_cast<std::uint16_t>((i*137+i*i*31)%513);
    for(int n=0;n<96;++n) {
        const int x=(-4100+(n*997)%8200)*256+n,z=(-4100+(n*617)%8200)*256-n;
        std::array<int,3> start{x,varied.surface_y(x,z)-8*256,z};
        const std::array<int,3> finish{x+((n*43)%257-128)*256,start[1]+((n*19)%129-64)*256,
            z+((n*71)%257-128)*256};
        const auto first=varied.shot_contact(start,finish);
        int sample_hit=-1;
        for(int step=0;step<=1024;++step) {
            std::array<int,3> point{};
            for(unsigned axis=0;axis<3;++axis)point[axis]=start[axis]+static_cast<int>(std::int64_t{finish[axis]-start[axis]}*step/1024);
            if(point[1]>varied.surface_y(point[0],point[2])+2){sample_hit=step;break;}
        }
        if(sample_hit>=0)check(first.has_value(),"terrain sweep missed dense sampled contact");
        if(first) {
            check(first->denominator>0 && first->numerator>=0 && first->numerator<=first->denominator,"invalid terrain contact fraction");
            if(sample_hit>=0)check(first->numerator*1024<=std::int64_t{sample_hit}*first->denominator,"terrain first contact was late");
            if(first->numerator)check(std::abs(first->position[1]-varied.surface_y(first->position[0],first->position[2]))<=3,
                "terrain contact did not lie on its triangle plane");
        }
    }
    // A hill shields a walker even though a full endpoint sweep would hit it.
    ArenaCombat shield(ridge);auto state=shield.state();
    auto& pilot=state.flight.pilots[0];pilot.vehicle=ArenaVehicle::walker;pilot.speed=0;
    pilot.position={0,-504*256,64*256};state.shots[0]={from,{0,0,128*256},10,2};
    shield.restore(state);shield.tick({}, {},trig);
    check(shield.state().health[0]==100 && !shield.state().shots[0].life,"enemy shot went through ridge into walker");
    // The same ground stop must not discard a legitimate hit before the hill.
    state=shield.state();state.shots[0]={{0,-500*256,-128*256},{0,0,128*256},10,2};
    state.flight.pilots[0].position={0,-496*256,-80*256};
    shield.restore(state);shield.tick({}, {},trig);
    check(shield.state().health[0]==88 && !shield.state().shots[0].life,"terrain stop discarded a preceding pilot hit");
    ArenaTerrain hills;
    for(unsigned z=0;z<9;++z)for(unsigned x=0;x<9;++x)
        hills.elevations[z*9+x]=static_cast<std::uint16_t>((4-std::abs(static_cast<int>(x)-4))*48
            +(4-std::abs(static_cast<int>(z)-4))*64);
    ArenaCombat terrain(hills),resumed;
    check(ArenaCombat::sentry_position(hills)[1]==-704*256,"sentry not above terrain");
    for(unsigned tick=0;tick<180;++tick) {
        std::array<AllRangeControls,2> input{};
        for(unsigned p=0;p<2;++p) {input[p].transform=tick==0;input[p].brake=tick>=15;input[p].pitch=tick>=15 && tick<23+p?-1:0;}
        terrain.tick(input,{tick>=26,tick>=26},trig);
        if(tick==40)resumed.restore(terrain.state());
        if(tick>40)resumed.tick(input,{tick>=26,tick>=26},trig);
    }
    check(terrain.state()==resumed.state(),"terrain combat restore diverged");
    check(terrain.state().clear_tick && terrain.state().damage_dealt[0] && terrain.state().damage_dealt[1]
        && terrain.state().health[0] && terrain.state().health[1],"two terrain walkers did not clear sentry");
    for(unsigned exposed=0;exposed<2;++exposed) {
        ArenaCombat life(hills);std::array<AllRangeControls,2> input{};
        input[exposed].transform=true;input[1-exposed].yaw=exposed?-1:1;
        life.tick(input,{},trig);input[exposed].transform=false;
        while(life.state().flight.ticks<900 && !life.state().respawn[exposed])life.tick(input,{},trig);
        check(life.state().respawn[exposed]==60 && life.state().health[1-exposed],"terrain walker did not naturally die with live partner");
        const auto dead=life.state().flight.pilots[exposed];
        for(unsigned tick=0;tick<60;++tick) {
            life.tick(input,{},trig);
            if(tick<59)check(life.state().flight.pilots[exposed]==dead,"dead terrain walker moved");
        }
        const auto& returned=life.state().flight.pilots[exposed];
        check(returned.vehicle==ArenaVehicle::flight && returned.active && life.state().health[exposed]==100
            && returned.position[1]==hills.surface_y(returned.position[0],returned.position[2])-256*256,
            "respawn lost terrain clearance or pilot slot");
    }
}
}
int main() try {
    const auto trig=trig_fixture();
    lock_checks(trig);
    authored_boss_checks(trig);
    patrol_checks(trig);
    weak_point_checks(trig);
    terrain_collision(trig);
    interior_collision(trig);
    training_room(trig);
    ArenaCombat game;
    for(unsigned tick=0;tick<30;++tick) fight(game,trig);
    check(game.state().damage_dealt[0]>0 && game.state().damage_dealt[1]>0,"both pilots must damage boss");
    auto saved=game.state();ArenaCombat restored;restored.restore(saved);
    game.tick({}, {true,true},trig,true);check(game.state()==saved,"pause changed combat");
    for(unsigned tick=30;tick<200;++tick) {fight(game,trig);fight(restored,trig);}
    check(game.state()==restored.state(),"combat restore continuation diverged");
    check(game.state().boss_health==0 && game.state().clear_tick>0,"boss not defeated");
    check(game.state().damage_dealt[0]+game.state().damage_dealt[1]==240,"damage ownership accounting wrong");
    check(game.state().health[0] && game.state().health[1],"two-pilot clear lost a pilot");
    for(const auto& shot:game.state().shots) check(!shot.life,"clear retained dangerous shots");
    for(unsigned fps:{30,60,120,240}) {
        ArenaCombat replay;starfox::timing::FixedStepClock clock;
        std::uint64_t last{};
        for(unsigned frame=1;frame<=fps*10;++frame) {
            const auto now=std::uint64_t{frame}*1000000000/fps;
            const auto batch=clock.advance(std::chrono::nanoseconds{now-last});last=now;
            for(unsigned step=0;step<batch.simulation_steps;++step) fight(replay,trig);
        }
        check(replay.state()==game.state(),"FPS changed combat outcome");
    }
    ArenaCombat passive;
    for(unsigned tick=0;tick<40;++tick) passive.tick({}, {},trig);
    check(passive.state().damage_received[0]+passive.state().damage_received[1]>0,
        "sentry projectiles did not damage approaching pilots before contact");
    for(unsigned tick=40;tick<100;++tick) passive.tick({}, {},trig);
    check(passive.state().boss_health==240,"boss took damage without player shots");
    check(passive.state().damage_received[0]+passive.state().damage_received[1]>0,"boss/contact damage never happened");
    ArenaCombat friendly;auto isolated=friendly.state();
    isolated.flight.pilots[0].position={1000*256,-256*256,-1000*256};
    isolated.flight.pilots[1].position={1000*256,-256*256,-900*256};
    friendly.restore(isolated);
    for(unsigned tick=0;tick<4;++tick) friendly.tick({}, {true,false},trig);
    check(friendly.state().health[1]==100,"friendly shot damaged partner");
    ArenaCombat lifecycle;auto wounded=lifecycle.state();
    wounded.health[0]=12;wounded.shots[0]=lethal(wounded.flight.pilots[0]);
    lifecycle.restore(wounded);lifecycle.tick({}, {},trig);
    check(!lifecycle.state().health[0] && !lifecycle.state().flight.pilots[0].active
        && lifecycle.state().respawn[0]==60 && lifecycle.state().reserves[0]==1,"death lifecycle not armed");
    for(unsigned tick=0;tick<60;++tick) lifecycle.tick({}, {},trig);
    check(lifecycle.state().health[0]==100 && lifecycle.state().flight.pilots[0].active
        && lifecycle.state().reserves[0]==1,"pilot did not respawn");
    ArenaCombat defeat;auto last_life=defeat.state();
    for(unsigned p=0;p<2;++p) {last_life.health[p]=12;last_life.reserves[p]=0;last_life.shots[p]=lethal(last_life.flight.pilots[p]);}
    defeat.restore(last_life);defeat.tick({}, {},trig);
    check(defeat.state().lost && !defeat.state().clear_tick,"team defeat not detected");
    auto invalid=game.state();invalid.shots[0].owner=3;
    bool rejected=false;try {game.restore(invalid);} catch(const std::invalid_argument&) {rejected=true;}
    check(rejected && game.state()==restored.state(),"invalid restore committed partial state");
    invalid=game.state();invalid.damage_dealt[0]=0;rejected=false;
    try {game.restore(invalid);} catch(const std::invalid_argument&) {rejected=true;}
    check(rejected && game.state()==restored.state(),"inconsistent damage state accepted");
    std::cout<<"arena combat checks passed; clear_tick="<<game.state().clear_tick
        <<" damage="<<game.state().damage_dealt[0]<<','<<game.state().damage_dealt[1]<<'\n';
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
