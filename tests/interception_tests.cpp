#include "starfox/simulation/interception.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
using namespace starfox::simulation;
namespace {
void check(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
template<class F> void rejects(F call) {bool caught=false;try {call();}catch(const std::invalid_argument&){caught=true;}check(caught,"invalid state accepted");}
InterceptionDefinition scenario() {
    InterceptionDefinition d;d.fleet_start={-80,0};d.contact_radius=4;
    d.threats={{1,11,{-100,0},0,2,20},{2,12,{0,100},0,2,30},{3,13,{100,0},100,1,60}};
    return d;
}
}
int main() try {
    auto definition=scenario();Interception game(definition);
    check(!game.select(1),"selected dormant threat");game.tick();check(game.select(1),"could not target active threat");
    for(unsigned i=0;i<20 && !game.state().engaged;++i)game.tick();
    check(game.state().engaged==1,"fleet never intercepted");
    const auto fight=game.state();check(!game.select(2),"redirected during fight");
    for(unsigned i=0;i<100;++i)game.tick(true);
    check(game.state()==fight,"pause advanced strategic clock");
    Interception resumed(definition);resumed.restore(fight);
    for(unsigned i=0;i<60;++i) {game.tick();resumed.tick();}
    check(game.state()==resumed.state(),"fight checkpoint diverged");
    check(game.state().home_health==70 && game.state().contacts[1].status==ThreatStatus::impacted,"other threat froze during encounter");
    check(game.state().contacts[0].position==fight.contacts[0].position,"engaged threat moved toward home");
    check(game.resolve(true) && !game.resolve(true),"encounter outcome repeated");
    check(!game.state().won,"pending launch omitted from victory");
    while(game.state().ticks<100)game.tick();
    check(game.select(3),"delayed threat not selectable");
    for(unsigned i=0;i<50 && !game.state().engaged;++i)game.tick();
    check(game.state().engaged==3 && game.resolve(true) && game.state().won,"relay did not win");
    const auto victory=game.state();game.tick();check(!game.select(2) && game.state()==victory,"terminal state advanced");
    resumed.restore(victory);check(resumed.state()==victory,"terminal restore failed");

    Interception retreat(definition);retreat.tick();retreat.select(1);
    while(!retreat.state().engaged)retreat.tick();
    check(retreat.resolve(false) && retreat.state().retreat_ticks==30,"defeat did not retreat");
    retreat.select(1);retreat.tick();check(!retreat.state().engaged && retreat.state().retreat_ticks==29,"immediate retry ignored retreat");
    Interception retry(definition);retry.restore(retreat.state());
    for(unsigned i=0;i<35;++i) {retreat.tick();retry.tick();}
    check(retreat.state()==retry.state(),"retreat resume diverged");

    auto lethal=definition;lethal.home_health=20;
    Interception loss(lethal);loss.tick();loss.select(1);
    while(!loss.state().engaged)loss.tick();
    for(unsigned i=0;i<60;++i)loss.tick();
    check(loss.state().lost && loss.state().engaged==1 && !loss.resolve(true),"home loss did not end active encounter");
    Interception lost_copy(lethal);lost_copy.restore(loss.state());check(lost_copy.state()==loss.state(),"loss snapshot invalid");

    auto tie=definition;tie.fleet_start={0,0};tie.contact_radius=1;tie.threats={{1,1,{2,0},0,1,100}};
    Interception last_chance(tie);last_chance.tick();last_chance.select(1);last_chance.tick();
    check(last_chance.state().engaged==1 && last_chance.state().home_health==100,"simultaneous contact lost priority");
    last_chance.resolve(true);check(last_chance.state().won,"last chance did not complete");

    auto reordered=definition;std::reverse(reordered.threats.begin(),reordered.threats.end());
    Interception canonical(reordered),ordered(definition);
    for(unsigned i=0;i<220;++i){canonical.tick();ordered.tick();}
    check(canonical.state()==ordered.state() && canonical.state().lost,"threat list order changed impacts");
    const auto prior=resumed.state();auto corrupt=prior;corrupt.definition.threats[0].mission=99;
    rejects([&]{resumed.restore(corrupt);});check(resumed.state()==prior,"failed restore mutated live state");
    corrupt=prior;corrupt.home_health=99;rejects([&]{resumed.restore(corrupt);});
    corrupt=fight;corrupt.engaged=99;rejects([&]{resumed.restore(corrupt);});
    corrupt=fight;corrupt.contacts[1].status=ThreatStatus::destroyed;corrupt.ticks=0;rejects([&]{resumed.restore(corrupt);});
    auto invalid=definition;invalid.threats[1].id=1;rejects([&]{Interception bad(invalid);});
    invalid=definition;invalid.fleet_speed=0;rejects([&]{Interception bad(invalid);});
    invalid=definition;invalid.threats[0].start={5000,0};rejects([&]{Interception bad(invalid);});
    std::cout<<"interception checks passed: travel, timed launches, concurrent impacts, pause, victory/defeat, retreat and exact scenario restore\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
