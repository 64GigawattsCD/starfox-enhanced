#include "starfox/simulation/arena_combat.hpp"
#include "starfox/timing/fixed_step.hpp"
#include <cmath>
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
ArenaShot lethal(const AllRangePilot& pilot) {
    auto position=pilot.position;position[2]+=100*256;
    return {position,{0,0,-100*256},10,2};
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
    terrain_collision(trig);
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
