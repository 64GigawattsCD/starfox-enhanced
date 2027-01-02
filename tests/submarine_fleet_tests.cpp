#include "starfox/simulation/submarine_fleet.hpp"
#include <cmath>
#include <numbers>
#include <iostream>
#include <string>
using namespace starfox::simulation;
#define check(value) do{if(!(value))throw std::runtime_error("submarine fleet check line "+std::to_string(__LINE__));}while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}check(caught);}
TrigTables trig_fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i){auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));bytes[512+i*2]=bits;bytes[513+i*2]=bits>>8;}
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}

int main() try {
    const auto trig=trig_fixture();
    std::vector<SubmarineSpawn> spawns{{{100,DockBodyKind::submarine,100},{0,300*256,0}},{{200,DockBodyKind::submarine,100},{0,300*256,400*256}}};
    std::vector<DockBodyDefinition> definitions{spawns[0].body,spawns[1].body};
    WaterTransferLane a{10,100,1,{{0,300,0},{0,0,0},{0,-128,0}},16};
    auto b=a;b.id=20;b.body=200;for(auto& p:b.points)p[2]=400;
    SubmarineTransfers docking(definitions,{a,b},{},0);
    SubmarineFleet fleet(spawns);
    std::array<SubmarineControls,2> controls{{{1,0,0,true},{0,0,0,false,true}}};
    fleet.tick(docking,controls,trig);check(fleet.body(100).position==spawns[0].position); // no owner
    std::array<SubmarineTransferRequest,2> requests{{{{10,1,{0,-128*256,0},true},true},{{20,1,{0,-128*256,400*256},true},true}}};
    docking.tick(requests);
    for(unsigned i=0;i<32;++i) {
        fleet.tick(docking,controls,trig);
        check(fleet.body(100).position==spawns[0].position && fleet.body(200).position==spawns[1].position);
        docking.tick();
    }
    check(docking.layer(0)==WaterLayer::lower && docking.layer(1)==WaterLayer::lower);
    SubmarineFleet p2_only(spawns),both(spawns);
    const std::array<SubmarineControls,2> p2_controls{{{0,0,0,false,true},{1,-1,1,false,false}}};
    const std::array<SubmarineControls,2> both_controls{{{1,1,-1,false,false},{1,-1,1,false,false}}};
    for(unsigned i=0;i<40;++i){p2_only.tick(docking,p2_controls,trig);both.tick(docking,both_controls,trig);}
    check(p2_only.body(100).position==spawns[0].position && p2_only.body(200).position!=spawns[1].position);
    check(both.body(100).position[0]>0 && both.body(200).position[0]<0);
    check(both.body(100).position[1]<spawns[0].position[1] && both.body(200).position[1]>spawns[1].position[1]);
    auto paused=fleet.save_state();fleet.tick(docking,controls,trig,true);check(fleet.save_state()==paused);
    for(unsigned i=0;i<90;++i) {
        fleet.tick(docking,controls,trig);
        check(fleet.body(200).position==spawns[1].position);
        check(fleet.body(100).position[2]<=272*256);
        auto reversed=spawns;std::reverse(reversed.begin(),reversed.end());SubmarineFleet resumed(reversed);
        resumed.load_state(fleet.save_state());auto uninterrupted=fleet;
        resumed.tick(docking,controls,trig);uninterrupted.tick(docking,controls,trig);
        check(resumed.save_state()==uninterrupted.save_state());
    }
    check(fleet.body(100).speed==0 && fleet.body(100).position[2]==272*256);
    // Drive, eject from the moved socket, save during ascent, and return to the parked body.
    auto moving=fleet;auto moved_docking=docking;const auto parked=moving.body(100).position;
    std::array<SubmarineTransferRequest,2> moved_request{};
    moved_request[0]={{10,1,parked,false,moving.socket_offset(100)},true};
    check(moved_docking.tick(moved_request)[0].transfer==WaterTransferResult::started);
    moving.tick(moved_docking,controls,trig);check(moving.body(100).position==parked);
    for(unsigned i=0;i<8;++i){moved_docking.tick();moving.tick(moved_docking,controls,trig);}
    SubmarineFleet resumed_fleet(spawns);resumed_fleet.load_state(moving.save_state());
    SubmarineTransfers resumed_docking(definitions,{a,b},{},0);resumed_docking.load_state(moved_docking.save_state());
    for(unsigned i=0;i<24;++i) {
        moved_docking.tick();moving.tick(moved_docking,controls,trig);
        resumed_docking.tick();resumed_fleet.tick(resumed_docking,controls,trig);
        check(moving.save_state()==resumed_fleet.save_state() && moved_docking.save_state()==resumed_docking.save_state());
    }
    check(moved_docking.layer(0)==WaterLayer::upper && moving.body(100).position==parked);
    moved_request[0]={{10,1,{0,-128*256,0},true,moving.socket_offset(100)},true};
    check(moved_docking.tick(moved_request)[0].transfer==WaterTransferResult::started);
    for(unsigned i=0;i<31;++i){moved_docking.tick();moving.tick(moved_docking,controls,trig);}
    const auto arrived=moved_docking.tick();check(arrived[0].arrival==parked && moved_docking.layer(0)==WaterLayer::lower);
    // Wrecks remain solid and cannot be driven by their former owner.
    docking.damage_body(200,100);auto wreck=fleet.body(200).position;
    controls[1]={1,1,1,true};for(unsigned i=0;i<10;++i)fleet.tick(docking,controls,trig);
    check(fleet.body(200).position==wreck && fleet.body(100).position[2]<=272*256);
    // Core death releases a persistent parked body; stale player input cannot move it.
    docking.damage_core(0,100);auto empty=fleet.body(100).position;
    for(unsigned i=0;i<10;++i)fleet.tick(docking,controls,trig);
    check(fleet.body(100).position==empty && fleet.body(100).speed==0 && fleet.body(100).vertical_speed==0);
    auto saved=fleet.save_state();
    for(unsigned n=0;n<saved.size();++n){rejects([&]{fleet.load_state(std::span<const std::uint8_t>{saved}.first(n));});check(fleet.save_state()==saved);}
    auto changed=spawns;changed[0].position[0]+=256;SubmarineFleet other(changed);
    rejects([&]{other.load_state(saved);});
    changed=spawns;changed[1].position=changed[0].position;rejects([&]{SubmarineFleet overlap(changed);});
    changed=spawns;changed[0].body.maximum_health=200;SubmarineFleet mismatch(changed);
    auto before=mismatch.save_state();rejects([&]{mismatch.tick(docking,controls,trig);});check(mismatch.save_state()==before);
    std::cout<<"Submarine fleet: owner routing, parked/sealed/wreck bodies, swept hull collision, pause and bound saves passed\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
