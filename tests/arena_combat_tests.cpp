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
}
int main() try {
    const auto trig=trig_fixture();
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
