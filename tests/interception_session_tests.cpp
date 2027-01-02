#include "starfox/simulation/interception_session.hpp"
#include "starfox/simulation/interception_save.hpp"
#include "starfox/input/wingman_controls.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
using namespace starfox::simulation;
void check_interception_save(const InterceptionSessionState&);
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F call) {bool caught=false;try{call();}catch(const std::exception&){caught=true;}check(caught,"invalid session accepted");}
TrigTables trig_fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i) {
        const auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));
        bytes[512+i*2]=static_cast<std::uint8_t>(bits);bytes[513+i*2]=static_cast<std::uint8_t>(bits>>8);
    }
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},
        starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}
InterceptionDefinition scenario() {
    InterceptionDefinition d;d.fleet_start={-80,0};d.contact_radius=4;
    d.threats={{1,11,{-100,0},0,2,20},{2,11,{0,30},0,1,30},{3,12,{1000,0},60,1,60}};
    return d;
}
std::array<AllRangeControls,2> controls(const InterceptionSession& session) {
    std::array<AllRangeControls,2> result{};
    if(!session.arena())return result;
    const auto step=session.arena()->state().flight.ticks;
    if(session.strategy().definition.lock_on) {
        for(auto& control:result){control.lock=true;control.brake=true;control.transform=step==0;}
    } else if(session.arena()->state().boss_program) {
        for(unsigned p=0;p<2;++p) {
            result[p].transform=step==0;result[p].brake=step>=15;
            if(step>=15 && step<23+p)result[p].pitch=-1;
        }
    } else result[0].brake=true;
    return result;
}
}
int main() try {
    {
        using namespace starfox::input;
        WingmanControls gate;
        check(gate.sample({a,0},true)==std::array<bool,2>{true,false},"P1 map swap not independent");
        check(gate.sample({a,a},true)==std::array<bool,2>{false,true},"held swap repeated or P2 lost");
        check(gate.sample({a,a},false)==std::array<bool,2>{} && !gate.allow_transform(0) && !gate.allow_transform(1),"contact turned held swap into transform");
        gate.sample({},false);check(gate.allow_transform(0) && gate.allow_transform(1),"release did not restore transform");
        check(gate.sample({a,0},false)==std::array<bool,2>{} && gate.allow_transform(0),"combat transform was blocked");
        check(gate.sample({a,0},true)==std::array<bool,2>{},"combat hold became map swap");
    }
    const auto trig=trig_fixture();const auto definition=scenario();
    std::vector<InterceptionMission> missions{{11,{},{},std::nullopt},{12,{},{},shield_sentry_program()}};
    InterceptionSession game(definition,missions);
    check(decode_interception_save(encode_interception_save(game.snapshot(),1234),1234)==game.snapshot(),"initial strategy save lost pending threats");
    game.tick({}, {},trig);check(game.select(1),"failed to select threat");
    check(decode_interception_save(encode_interception_save(game.snapshot(),1234),1234)==game.snapshot(),"travel save lost selection");
    while(!game.arena())game.tick({}, {},trig);
    check(game.arena()->state().flight.ticks==0,"contact consumed an extra combat tick");
    for(unsigned i=0;i<20;++i)game.tick(controls(game),{true,true},trig);
    const auto snapshot=game.snapshot();
    for(unsigned i=0;i<50;++i)game.tick({}, {},trig,true);
    check(game.snapshot()==snapshot,"pause advanced one of the clocks");
    check_interception_save(snapshot);
    InterceptionSession resumed(definition,missions);resumed.restore(decode_interception_save(encode_interception_save(snapshot,1234),1234));
    unsigned clears=0;bool pressure_seen=false,second_seen=false;
    for(unsigned i=0;i<2000 && !game.strategy().won;++i) {
        if(!game.arena() && game.strategy().ticks>=60) {game.select(3);resumed.select(3);}
        const auto input=controls(game);
        const auto first=game.tick(input,{true,true},trig),second=resumed.tick(input,{true,true},trig);
        check(first==second && game.snapshot()==resumed.snapshot(),"interception/arena continuation diverged");
        if(game.strategy().home_health==70)pressure_seen=true;
        if(game.arena() && game.arena()->state().boss_program) {
            second_seen=true;
            if(game.arena()->state().flight.ticks==45) {
                const auto partial=game.snapshot();check_interception_save(partial);
                InterceptionSession restored(definition,missions);restored.restore(decode_interception_save(encode_interception_save(partial,1234),1234));
                check(restored.snapshot()==partial,"shield encounter checkpoint lost parts/program");
            }
        }
        if(first) {
            check(first->outcome==InterceptionOutcome::cleared && first->damage[0] && first->damage[1],"clear lacked both pilot contributions");
            ++clears;
        }
    }
    check(game.strategy().won && clears==2 && pressure_seen && second_seen,"strategic multi-encounter route did not win");
    check(decode_interception_save(encode_interception_save(game.snapshot(),1234),1234)==game.snapshot(),"victory save lost outcome");
    check(!game.tick({}, {},trig),"terminal victory emitted another event");

    auto fatal=definition;fatal.home_health=20;
    InterceptionSession loss(fatal,missions);loss.tick({}, {},trig);loss.select(1);
    std::optional<InterceptionEvent> event;
    for(unsigned i=0;i<50 && !event;++i)event=loss.tick({}, {},trig);
    check(event && event->outcome==InterceptionOutcome::home_lost && loss.arena(),"home loss did not abort active combat");
    const auto frozen=loss.snapshot();check(!loss.tick({}, {},trig) && loss.snapshot()==frozen,"loss advanced or emitted twice");
    InterceptionSession lost_copy(fatal,missions);lost_copy.restore(decode_interception_save(encode_interception_save(frozen,1234),1234));check(lost_copy.snapshot()==frozen,"loss checkpoint failed");

    auto simultaneous=fatal;simultaneous.threats[1].start={0,6};simultaneous.threats[1].speed=2;
    InterceptionSession arrival_loss(simultaneous,missions);arrival_loss.tick({}, {},trig);arrival_loss.select(1);
    arrival_loss.tick({}, {},trig);const auto arrival_event=arrival_loss.tick({}, {},trig);
    check(arrival_event && arrival_event->outcome==InterceptionOutcome::home_lost && arrival_loss.arena()
        && arrival_loss.arena()->state().flight.ticks==0,"same-tick contact/home loss left incomplete encounter ownership");
    InterceptionSession arrival_copy(simultaneous,missions);arrival_copy.restore(arrival_loss.snapshot());

    // No-fire walkers lose naturally: their actual arena outcome releases the
    // threat and starts retreat, rather than a manually injected result.
    auto single=definition;single.threats.resize(1);
    InterceptionSession defeat(single,missions);defeat.tick({}, {},trig);defeat.select(1);
    event.reset();
    for(unsigned i=0;i<4000 && !event;++i) {
        std::array<AllRangeControls,2> idle{};
        if(defeat.arena())for(unsigned p=0;p<2;++p) {
            idle[p].transform=defeat.arena()->state().flight.pilots[p].vehicle==ArenaVehicle::flight;
            idle[p].brake=true;
        }
        event=defeat.tick(idle,{},trig);
    }
    if(!event && defeat.arena())std::cerr<<"no-fire fixture ended: arena ticks="<<defeat.arena()->state().flight.ticks
        <<" health="<<defeat.arena()->state().health[0]<<','<<defeat.arena()->state().health[1]
        <<" reserves="<<unsigned(defeat.arena()->state().reserves[0])<<','<<unsigned(defeat.arena()->state().reserves[1])<<'\n';
    check(event && event->outcome==InterceptionOutcome::defeated && !defeat.arena() && defeat.strategy().retreat_ticks==30,
        "natural team defeat did not return to strategy with cooldown");
    InterceptionSession defeated_copy(single,missions);defeated_copy.restore(decode_interception_save(encode_interception_save(defeat.snapshot(),1234),1234));
    check(defeated_copy.snapshot()==defeat.snapshot(),"retreat checkpoint failed");

    const auto before=resumed.snapshot();auto corrupt=snapshot;corrupt.missions[0].id=99;
    rejects([&]{resumed.restore(corrupt);});check(resumed.snapshot()==before,"failed session restore mutated live state");
    corrupt=snapshot;corrupt.arena.reset();rejects([&]{resumed.restore(corrupt);});
    corrupt=snapshot;corrupt.arena->boss_program=pulse_sentry_program();rejects([&]{resumed.restore(corrupt);});
    auto missing=missions;missing.pop_back();rejects([&]{InterceptionSession bad(definition,missing);});

    auto mixed_definition=definition;mixed_definition.ships={ArenaShip::interceptor,ArenaShip::sentinel};
    InterceptionSession mixed(mixed_definition,missions);
    auto mixed_bytes=encode_interception_save(mixed.snapshot(),1234);
    check(mixed_bytes[8]==2 && decode_interception_save(mixed_bytes,1234)==mixed.snapshot(),"fleet classes missing from initial save");
    mixed.tick({}, {},trig);check(mixed.select(1),"mixed fleet selection failed");
    while(!mixed.arena())mixed.tick({}, {},trig);
    for(unsigned p=0;p<2;++p)check(mixed.arena()->state().flight.pilots[p].ship==mixed_definition.ships[p],"contact changed fleet classes");
    for(unsigned i=0;i<20;++i)mixed.tick(controls(mixed),{true,true},trig);
    check_interception_save(mixed.snapshot());
    mixed_bytes=encode_interception_save(mixed.snapshot(),1234);
    InterceptionSession mixed_copy(mixed_definition,missions);mixed_copy.restore(decode_interception_save(mixed_bytes,1234));
    for(unsigned i=0;i<80;++i){const auto input=controls(mixed);mixed.tick(input,{true,true},trig);mixed_copy.tick(input,{true,true},trig);}
    check(mixed.snapshot()==mixed_copy.snapshot(),"mixed fleet saved continuation diverged");
    const auto preserved=mixed_copy.snapshot();auto foreign=decode_interception_save(mixed_bytes,1234);
    foreign.arena->flight.pilots[0].ship=ArenaShip::balanced;
    rejects([&]{mixed_copy.restore(foreign);});check(mixed_copy.snapshot()==preserved,"rejected class restore changed live session");
    rejects([&]{game.restore(decode_interception_save(mixed_bytes,1234));});
    mixed_definition.ships[0]=static_cast<ArenaShip>(255);rejects([&]{InterceptionSession invalid(mixed_definition,missions);});
    for(const auto ships:{ArenaShips{},ArenaShips{ArenaShip::interceptor,ArenaShip::sentinel}}) {
        auto enabled=definition;enabled.lock_on=true;enabled.ships=ships;
        InterceptionSession locked(enabled,missions);locked.tick({}, {},trig);locked.select(1);
        while(!locked.arena())locked.tick({}, {},trig);
        check(locked.arena()->state().lock_on,"contact lost authored targeting rules");
        for(unsigned i=0;i<11;++i)locked.tick(controls(locked),{true,true},trig);
        const auto checkpoint=locked.snapshot();check_interception_save(checkpoint);
        const auto bytes=encode_interception_save(checkpoint,1234);
        check(bytes[8]==3 && bytes[12]==3,"targeting rules missing from combined save version");
        InterceptionSession copy(enabled,missions);copy.restore(decode_interception_save(bytes,1234));
        auto wrong=checkpoint;wrong.arena->lock_on=false;
        rejects([&]{copy.restore(wrong);});check(copy.snapshot()==checkpoint,"bad targeting restore mutated session");
        rejects([&]{game.restore(checkpoint);});
        unsigned victories=0;
        for(unsigned i=0;i<2000 && !locked.strategy().won && !locked.strategy().lost;++i) {
            if(!locked.arena()){locked.select(3);copy.select(3);}
            const auto input=controls(locked);
            const auto first=locked.tick(input,{true,true},trig),second=copy.tick(input,{true,true},trig);
            check(first==second && locked.snapshot()==copy.snapshot(),"authored targeting save continuation diverged");
            if(first && first->outcome==InterceptionOutcome::cleared){++victories;check(first->damage[0] && first->damage[1],"lock-on clear lost co-op contribution");}
        }
        check(locked.strategy().won && victories==2,"lock-on strategic route did not win both encounters");
        check_interception_save(locked.snapshot());
    }
    {
        auto crew=definition;crew.lock_on=true;
        crew.crew=InterceptionCrew{{"FOX","FALCO","PEPPY","SLIPPY"},{ArenaShip::sentinel,ArenaShip::interceptor}};
        InterceptionSession owned(crew,missions);
        check(!game.switch_wingman(0) && !owned.switch_wingman(2),"invalid wingman switch accepted");
        check(owned.switch_wingman(0) && active_pilot_name(owned.strategy(),0)=="PEPPY" && active_pilot_name(owned.strategy(),1)=="FALCO","switch changed partner ownership");
        check(owned.strategy().ticks==0 && owned.switch_wingman(1),"map switch advanced clock");
        check_interception_save(owned.snapshot());
        owned.tick({}, {},trig);owned.select(1);
        while(!owned.arena())owned.tick({}, {},trig);
        check(!owned.switch_wingman(0),"combat allowed crew switch");
        for(unsigned p=0;p<2;++p)check(owned.arena()->state().flight.pilots[p].ship==crew.crew->reserves[p],"reserve handling lost at contact");
        for(unsigned i=0;i<11;++i)owned.tick(controls(owned),{true,true},trig);
        const auto checkpoint=owned.snapshot();check_interception_save(checkpoint);
        const auto bytes=encode_interception_save(checkpoint,1234);check(bytes[8]==4,"crew save did not use version 4");
        InterceptionSession copy(crew,missions);copy.restore(decode_interception_save(bytes,1234));
        auto wrong=checkpoint;wrong.strategy.reserve_selected[0]=false;
        rejects([&]{copy.restore(wrong);});check(copy.snapshot()==checkpoint,"rejected crew restore mutated session");
        wrong=checkpoint;wrong.strategy.definition.crew->names[0]="OTHER";rejects([&]{copy.restore(wrong);});
        unsigned clears=0;
        for(unsigned i=0;i<2000 && !owned.strategy().won && !owned.strategy().lost;++i) {
            if(!owned.arena()){owned.select(3);copy.select(3);}
            const auto input=controls(owned);const auto a=owned.tick(input,{true,true},trig),b=copy.tick(input,{true,true},trig);
            check(a==b && owned.snapshot()==copy.snapshot(),"crew checkpoint continuation diverged");
            if(a && a->outcome==InterceptionOutcome::cleared){++clears;check(a->damage[0] && a->damage[1],"reserve crew lost co-op contribution");}
        }
        check(owned.strategy().won && clears==2 && !owned.switch_wingman(1),"crew route failed or terminal switch accepted");
        check_interception_save(owned.snapshot());
        for(const auto name:{"","FOX","lowercase"," NAME","NAME ","TOO-LONG-NAME!"}) {
            auto invalid=crew;invalid.crew->names[2]=name;rejects([&]{InterceptionSession bad(invalid,missions);});
        }
        auto invalid=crew;invalid.crew->reserves[0]=static_cast<ArenaShip>(255);rejects([&]{InterceptionSession bad(invalid,missions);});
        auto legacy=InterceptionSession(definition,missions).snapshot();legacy.strategy.reserve_selected[0]=true;
        rejects([&]{encode_interception_save(legacy,1234);});
    }
    std::cout<<"interception session checks passed: co-op routes, independent crew, input edges and exact checkpoint continuation\n";
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
