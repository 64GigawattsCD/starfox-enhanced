#include "starfox/simulation/dockable_world.hpp"
#include <iostream>
using namespace starfox::simulation;
void check(bool ok){if(!ok)throw std::runtime_error("dockable world check failed");}
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}check(caught);}
DockPoint q(int x,int y,int z){return {x*256,y*256,z*256};}
int main() {
    DockSite site{{10,DockBodyKind::mech,150}};
    const std::array<DockPoint,2> initial{q(0,-120,0),q(0,-160,0)};
    DockableWorld world({site},{},initial);
    std::array<DockWorldInput,2> inputs{{{q(0,-48,0),{10}},{q(0,-48,0),{10}}}};
    auto result=world.tick(inputs);
    check(result[0].ownership==DockingResult::docked && result[1].ownership==DockingResult::occupied);
    check(world.cores()[0]==q(0,-48,0) && world.cores()[1]==initial[1]);
    world.damage_core(0,15);world.damage_body(10,30);
    inputs[0].action={0,true};result=world.tick(inputs);
    check(result[0].ownership==DockingResult::ejected && result[1].ownership==DockingResult::docked);
    check(world.cores()[0]==q(0,-112,0) && world.ownership().bodies[0].health==120 && world.ownership().cores[0].health==85);
    auto before=world.save_state();world.tick(inputs,true);check(world.save_state()==before);
    // Disconnection cannot release P2; restoration preserves body/core position.
    inputs[0]={world.cores()[0],{}};inputs[1].action={0,true,false};
    world.tick(inputs);check(world.ownership().cores[1].body==10);
    DockableWorld resumed({site},{},initial);resumed.load_state(world.save_state());
    for(unsigned tick=0;tick<10;++tick) {
        inputs={{{world.cores()[0],{}},{world.cores()[1],{}}}};
        if(tick==1)inputs[1].action={0,true};
        if(tick==3)inputs[0]={q(0,-48,0),{10}};
        world.tick(inputs);resumed.tick(inputs);check(world.save_state()==resumed.save_state());
    }
    // Both endpoints miss the socket, but the swept path crosses its opening.
    DockableWorld sweep({site},{},{q(-64,-64,0),q(200,-120,0)});
    result=sweep.tick({{{q(64,-64,0),{10}},{q(200,-120,0),{}}}});
    check(result[0].ownership==DockingResult::docked);
    DockableWorld miss({site},{},{q(-64,-65,0),q(200,-120,0)});
    result=miss.tick({{{q(64,-65,0),{10}},{q(200,-120,0),{}}}});
    check(result[0].clearance==DockClearance::outside_socket && !miss.ownership().cores[0].body);
    // A docking request does not allow approaching through the closed hull.
    DockableWorld underside({site},{},{q(0,70,0),q(200,-120,0)});
    result=underside.tick({{{q(0,-48,0),{10}},{q(200,-120,0),{}}}});
    check(result[0].clearance==DockClearance::blocked && underside.cores()[0]==q(0,70,0));
    DockSite long_exit=site;long_exit.egress_offset={0,-224,0};
    ArenaInterior roof{{{1,{-40,-160,-40},{40,-150,40}}}};
    DockableWorld blocked({long_exit},roof,{q(0,-100,0),q(200,-100,0)});
    blocked.tick({{{q(0,-48,0),{10}},{q(200,-100,0),{}}}});
    result=blocked.tick({{{{}, {0,true}}, {q(200,-100,0),{}}}});
    check(result[0].clearance==DockClearance::blocked && blocked.ownership().cores[0].body==10 && blocked.cores()[0]==q(0,-48,0));
    blocked.damage_body(10,999);result=blocked.tick({{{{},{}},{q(200,-100,0),{}}}});
    check(result[0].clearance==DockClearance::blocked && blocked.ownership().cores[0].body==10);
    DockableWorld wreck({site},{},initial);wreck.tick({{{q(0,-48,0),{10}},{initial[1],{}}}});wreck.damage_body(10,999);
    result=wreck.tick({{{{}, {0,false,false}},{initial[1],{}}}});
    check(result[0].ownership==DockingResult::ejected && wreck.cores()[0]==q(0,-112,0) && wreck.ownership().cores[0].health==100);
    result=wreck.tick({{{q(0,-48,0),{10}},{initial[1],{}}}});check(result[0].ownership==DockingResult::unavailable);
    // Two distinct physical bodies operate independently in one authored room.
    DockSite tank{{20,DockBodyKind::tank,300}};tank.position={256,0,0};
    DockableWorld mixed({tank,long_exit},roof,{q(0,-100,0),q(256,-100,0)});
    result=mixed.tick({{{q(0,-48,0),{10}},{q(256,-48,0),{20}}}});
    check(result[0].ownership==DockingResult::docked && result[1].ownership==DockingResult::docked);
    const auto both_docked=mixed.save_state();
    DockableWorld mixed_resume({long_exit,tank},roof,{q(0,-100,0),q(256,-100,0)});mixed_resume.load_state(both_docked);
    const std::array<DockWorldInput,2> eject_both{{{{},{0,true}},{{},{0,true}}}};
    result=mixed.tick(eject_both);mixed_resume.tick(eject_both);
    check(result[0].clearance==DockClearance::blocked && result[1].ownership==DockingResult::ejected);
    check(mixed.ownership().cores[0].body==10 && mixed.ownership().cores[1].body==0);
    check(mixed.cores()[1]==q(256,-112,0) && mixed.save_state()==mixed_resume.save_state());
    mixed.tick({{{{},{}},{q(256,-48,0),{20}}}});
    check(mixed.ownership().cores[1].body==20 && mixed.ownership().bodies[1].health==300);
    // Free flight cannot tunnel through another body's occupied or empty hull.
    DockableWorld collision({site},{},{q(-64,0,0),q(200,-100,0)});
    result=collision.tick({{{q(64,0,0),{}},{q(200,-100,0),{}}}});
    check(result[0].clearance==DockClearance::blocked && collision.cores()[0]==q(-64,0,0));
    ArenaInterior approach_wall{{{2,{-40,-90,-40},{40,-80,40}}}};
    DockableWorld wall({site},approach_wall,initial);
    result=wall.tick({{{q(0,-48,0),{10}},{initial[1],{}}}});
    check(result[0].clearance==DockClearance::blocked && !wall.ownership().cores[0].body);
    auto moved_wall=roof;moved_wall.solids[0].minimum[1]=-170;
    DockableWorld different_room({long_exit,tank},moved_wall,{q(0,-100,0),q(256,-100,0)});
    rejects([&]{different_room.load_state(both_docked);});
    DockSite overlapping=site;overlapping.body.id=30;overlapping.position={10,0,0};
    rejects([&]{DockableWorld overlapping_world({site,overlapping},{},initial);});
    // Complete component bytes are bound to geometry and reject partial loads.
    const auto saved=world.save_state();
    for(std::size_t n=0;n<saved.size();++n){rejects([&]{world.load_state(std::span(saved).first(n));});check(world.save_state()==saved);}
    auto invalid=saved;invalid.push_back(0);rejects([&]{world.load_state(invalid);});check(world.save_state()==saved);
    invalid=saved;invalid[0]=2;rejects([&]{world.load_state(invalid);});
    invalid=saved;std::fill(invalid.end()-24,invalid.end()-12,0);rejects([&]{world.load_state(invalid);});check(world.save_state()==saved);
    DockSite changed=site;changed.egress_offset={0,-120,0};DockableWorld changed_world({changed},{},initial);
    rejects([&]{changed_world.load_state(saved);});
    const auto atomic=world.save_state();inputs={{{q(0,-8000,0),{}},{q(200,-100,0),{}}}};
    // P1 is docked here; P2 is free, so invalidate P2 to check whole-tick rollback.
    inputs[1].desired_position=q(0,-8000,0);rejects([&]{world.tick(inputs);});check(world.save_state()==atomic);
    changed=site;changed.body.kind=DockBodyKind::submarine;rejects([&]{DockableWorld invalid_world({changed},{},initial);});
    changed=site;changed.socket_offset={0,0,0};rejects([&]{DockableWorld invalid_world({changed},{},initial);});
    std::cout<<"dockable world: swept sockets, hull/roof blocking, handoff, wreck egress, save continuation passed\n";
}
