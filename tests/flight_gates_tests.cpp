#include "starfox/simulation/flight_gates.hpp"
#include <iostream>
#include "starfox/app/flight_gate_status.hpp"
using namespace starfox::simulation;
void check(bool okay){if(!okay)throw std::runtime_error("Flight gate check failed");}
template<class F>void rejects(F f){bool rejected=false;try{f();}catch(const std::invalid_argument&){rejected=true;}check(rejected);}
template<class T>void rejects_state(T& target,const std::vector<std::uint8_t>& bytes) {
    const auto before=target.save_state();bool rejected=false;
    try{target.load_state(bytes);}catch(const std::exception&){rejected=true;}
    check(rejected && target.save_state()==before);
}
int main() try {
    std::vector<FlightGate> gates;for(unsigned i=1;i<=7;++i)gates.push_back({i*100,0,0,10,10});
    OrderedFlightGates team{gates};
    std::array<GatePilot,2> pilots{{{0,0,true,1},{0,0,true,1}}};team.advance(0,pilots);
    for(unsigned i=1;i<=7;++i)team.advance(i*100,pilots);
    check(team.complete() && team.alternate_route(true) && !team.alternate_route(false));
    for(unsigned i=0;i<7;++i)check(team.state().cleared_by[i]==3);
    auto complete=team.state();team.advance(700,pilots);check(team.state()==complete);
    OrderedFlightGates split{gates};split.advance(0,pilots);split.advance(300,pilots);auto resumed=split;
    split.advance(700,pilots);resumed.advance(700,pilots);check(split.state()==resumed.state() && split.state()==team.state());
    OrderedFlightGates solo{gates};pilots[1].active=false;solo.advance(0,pilots);solo.advance(700,pilots);check(solo.complete() && solo.state().cleared_by[6]==1);
    OrderedFlightGates second{gates};pilots[0].active=false;pilots[1].active=true;second.advance(0,pilots);second.advance(700,pilots);check(second.complete() && second.state().cleared_by[0]==2);
    OrderedFlightGates miss{gates};pilots[0]={100,0,true,1};pilots[1]={100,0,true,1};miss.advance(0,pilots);miss.advance(100,pilots);check(miss.state().failed && !miss.complete());
    pilots[0].x=0;pilots[1].x=0;miss.advance(700,pilots);check(miss.state().failed && !miss.alternate_route(true));
    OrderedFlightGates sweep{{{50,0,0,1,1}}};pilots[0]={-100,0,true,1};pilots[1].active=false;sweep.advance(0,pilots);pilots[0].x=100;sweep.advance(100,pilots);check(sweep.complete());
    OrderedFlightGates respawn{{{50,0,0,10,10}}};pilots[0]={0,0,true,1};respawn.advance(0,pilots);pilots[0].incarnation=2;respawn.advance(100,pilots);check(respawn.state().failed);
    OrderedFlightGates reused{{{50,0,0,10,10}}};pilots[0]={0,0,true,1};reused.advance(0,pilots);
    pilots[0].incarnation=(std::uint64_t{1}<<32)+1;reused.advance(100,pilots);check(reused.state().failed);
    for(int x:{-11,-10,10,11}) {
        OrderedFlightGates edge{{{50,0,0,10,10}}};pilots[0]={x,0,true,1};edge.advance(0,pilots);edge.advance(100,pilots);check(edge.complete()==(x>=-10 && x<=10));
    }
    OrderedFlightGates alternating{gates};pilots={{{0,0,true,1},{100,0,true,1}}};alternating.advance(0,pilots);
    for(unsigned i=1;i<=7;++i) {
        const unsigned owner=(i-1)%2;pilots[owner].x=0;pilots[1-owner].x=100;alternating.advance(i*100,pilots);
        check(alternating.state().cleared_by[i-1]==(1U<<owner));
    }
    check(alternating.complete());
    OrderedFlightGates fractional{{{1,0,0,1,1}}};pilots={{{0,0,true,1},{0,0,false,1}}};fractional.advance(0,pilots);pilots[0].x=4;fractional.advance(3,pilots);check(fractional.state().failed);
    OrderedFlightGates wide{{{1U<<23,0,0,1,1}}};pilots[0].x=-65536;wide.advance(0,pilots);pilots[0].x=65536;wide.advance(1U<<24,pilots);check(wide.complete());
    OrderedFlightGates vertical{{{50,0,0,10,10}}};pilots[0]={0,11,true,1};vertical.advance(0,pilots);vertical.advance(100,pilots);check(vertical.state().failed);
    OrderedFlightGates appeared{{{50,0,0,10,10}}};pilots[0]={0,0,false,1};appeared.advance(0,pilots);pilots[0].active=true;appeared.advance(100,pilots);check(appeared.state().failed);
    OrderedFlightGates late{gates};late.advance(100,pilots);check(late.state().failed);
    const auto before=team.state();rejects([&]{team.advance(699,pilots);});check(team.state()==before);
    pilots[0].x=65537;rejects([&]{team.advance(800,pilots);});check(team.state()==before);
    rejects([]{OrderedFlightGates bad{{}};});rejects([]{OrderedFlightGates bad{{{100,0,0,0,10}}};});
    rejects([]{OrderedFlightGates bad{{{100,0,0,10,10},{100,0,0,10,10}}};});
    // P2 reaches the plane first and misses; P1 behind still gets its turn.
    OrderedFlightGates stagger{{{100,0,0,10,10}}};
    pilots={{{0,0,true,1,-20},{50,0,true,2,20}}};stagger.advance(0,pilots);
    stagger.advance(80,pilots);check(!stagger.state().failed && !stagger.complete() && stagger.state().passed_by[0]==2);
    auto stagger_copy=stagger;
    stagger.advance(120,pilots);stagger_copy.advance(120,pilots);
    check(stagger.complete() && stagger.state().cleared_by[0]==1 && stagger.state()==stagger_copy.state());
    // Cross at the pilot's plane, not at the shared reference plane.
    OrderedFlightGates depth_sweep{{{100,0,0,1,1}}};
    pilots={{{100,0,false,1},{-10,0,true,2,20}}};depth_sweep.advance(70,pilots);
    pilots[1].x=10;depth_sweep.advance(90,pilots);
    check(depth_sweep.complete() && depth_sweep.state().cleared_by[0]==2);
    // Relative movement alone can cross while the shared reference is still.
    OrderedFlightGates stationary{{{100,0,0,10,10}}};
    pilots={{{0,0,false,1,-30},{0,0,true,2,-20}}};stationary.advance(90,pilots);
    pilots[1].depth=20;stationary.advance(90,pilots);check(stationary.complete());
    OrderedFlightGates depth_respawn{{{100,0,0,10,10}}};
    pilots={{{0,0,false,1},{0,0,true,2,-20}}};depth_respawn.advance(80,pilots);
    pilots[1].depth=20;pilots[1].incarnation=3;depth_respawn.advance(100,pilots);
    check(depth_respawn.state().failed && !depth_respawn.complete());
    // Missing a plane cannot be repaired by backing up and crossing again.
    OrderedFlightGates retry_plane{{{100,0,0,10,10}}};
    pilots={{{0,0,true,1,-100},{50,0,true,2,20}}};retry_plane.advance(70,pilots);
    retry_plane.advance(80,pilots);pilots[1].depth=-20;pilots[1].x=0;retry_plane.advance(80,pilots);
    pilots[1].depth=20;retry_plane.advance(80,pilots);check(retry_plane.state().cleared_by[0]==0);
    OrderedFlightGates depth_bounds{{{100,0,0,10,10}}};
    pilots={{{0,0,true,1},{0,0,true,2}}};depth_bounds.advance(0,pilots);const auto valid=depth_bounds.state();
    pilots[1].depth=32768;rejects([&]{depth_bounds.advance(1,pilots);});check(depth_bounds.state()==valid);
    pilots={{{0,0,true,1},{0,0,true,2}}};
    RailFlightGates wrap{{{20,0,0,10,10}},100};wrap.advance(65530,pilots);wrap.advance(14,pilots);
    check(wrap.gates().complete() && wrap.gates().state().cleared_by[0]==3);
    wrap.advance(0,pilots);check(wrap.gates().complete());
    RailFlightGates backward{{{20,0,0,10,10}},100};backward.advance(200,pilots);backward.advance(199,pilots);
    backward.advance(220,pilots);check(backward.gates().state().failed && !backward.gates().complete());
    RailFlightGates jump{{{20,0,0,10,10}},100};jump.advance(0,pilots);jump.advance(101,pilots);check(jump.gates().state().failed);
    RailFlightGates boundary{{{100,0,0,10,10}},100};boundary.advance(0,pilots);boundary.advance(0,pilots);
    auto rail_copy=boundary;boundary.advance(100,pilots);rail_copy.advance(100,pilots);
    check(boundary.gates().complete() && boundary.gates().state()==rail_copy.gates().state());
    rejects([]{RailFlightGates bad{{{20,0,0,10,10}},0};});
    rejects([]{RailFlightGates bad{{{20,0,0,10,10}},32768};});
    OrderedFlightGates failed_early{{{20,0,0,10,10}}};failed_early.fail();failed_early.advance(0,pilots);
    failed_early.advance(20,pilots);check(failed_early.state().failed && !failed_early.complete());
    // Persist the pending crossing instead of copying a live C++ object.
    OrderedFlightGates pending{{{100,0,0,10,10}}};
    pilots={{{0,0,true,1,-20},{50,0,true,(std::uint64_t{1}<<40)+2,20}}};
    pending.advance(0,pilots);pending.advance(80,pilots);
    const auto pending_bytes=pending.save_state();
    OrderedFlightGates loaded{{{100,0,0,10,10}}};loaded.load_state(pending_bytes);
    check(loaded.state()==pending.state() && loaded.save_state()==pending_bytes);
    loaded.advance(120,pilots);pending.advance(120,pilots);check(loaded.state()==pending.state() && loaded.complete());
    for(const auto* sample:{&pending,&miss,&team,&failed_early}) {
        auto restored=*sample;restored.load_state(sample->save_state());check(restored.state()==sample->state());
    }
    OrderedFlightGates fresh{{{100,0,0,10,10}}};fresh.load_state(fresh.save_state());check(!fresh.state().initialized);
    for(std::size_t size=0;size<pending_bytes.size();++size)
        rejects_state(loaded,std::vector<std::uint8_t>(pending_bytes.begin(),pending_bytes.begin()+size));
    auto corrupt=pending_bytes;corrupt.push_back(0);rejects_state(loaded,corrupt);
    corrupt=pending_bytes;corrupt[0]=2;rejects_state(loaded,corrupt);
    corrupt=pending_bytes;corrupt[30]=2;rejects_state(loaded,corrupt); // Invalid initialized boolean.
    corrupt=pending_bytes;corrupt[29]=1;rejects_state(loaded,corrupt); // Invented clear prefix.
    corrupt=pending_bytes;corrupt[74]=3;rejects_state(loaded,corrupt); // Owners without corresponding passes.
    corrupt=pending_bytes;corrupt[74+64]=4;rejects_state(loaded,corrupt); // Invalid pilot mask.
    OrderedFlightGates changed{{{100,1,0,10,10}}};rejects_state(changed,pending_bytes);
    // Native 16-bit reference is essential when resuming over a wrap.
    RailFlightGates rail_saved{{{100,0,0,10,10}},100};
    pilots={{{0,0,true,1},{0,0,true,2}}};rail_saved.advance(65500,pilots);rail_saved.advance(14,pilots);
    const auto rail_bytes=rail_saved.save_state();RailFlightGates rail_loaded{{{100,0,0,10,10}},100};
    rail_loaded.load_state(rail_bytes);check(rail_loaded.save_state()==rail_bytes);
    rail_saved.advance(64,pilots);rail_loaded.advance(64,pilots);
    check(rail_saved.gates().complete() && rail_saved.save_state()==rail_loaded.save_state());
    RailFlightGates different_step{{{100,0,0,10,10}},99};rejects_state(different_step,rail_bytes);
    for(std::size_t size=0;size<rail_bytes.size();++size)
        rejects_state(rail_loaded,std::vector<std::uint8_t>(rail_bytes.begin(),rail_bytes.begin()+size));
    corrupt=rail_bytes;corrupt.push_back(0);rejects_state(rail_loaded,corrupt);
    RailFlightGates failed_loaded{{{20,0,0,10,10}},100};failed_loaded.load_state(backward.save_state());
    failed_loaded.advance(300,pilots);check(failed_loaded.gates().state().failed);
    // Authored cursors activate without a source-tick fixture or control flags.
    const auto authored=[] {return AuthoredFlightGates{0x018003,1000,{{100,0,0,10,10}},100};};
    auto waiting=authored();const auto waiting_bytes=waiting.save_state();
    pilots={{{0,0,true,1},{0,0,true,2}}};
    waiting.observe(0x018004,900,5000,pilots);
    waiting.observe(0x018003,-1,5000,pilots);
    waiting.observe(0x018003,1001,5000,pilots);
    check(!waiting.active() && waiting.save_state()==waiting_bytes);
    auto pending_origin=authored();pending_origin.load_state(waiting_bytes);
    pending_origin.observe(0x018003,900,65500,pilots);check(pending_origin.active());
    pending_origin.observe(0x018004,500,14,pilots);check(pending_origin.gates().state().distance==50);
    const auto active_bytes=pending_origin.save_state();auto loaded_origin=authored();loaded_origin.load_state(active_bytes);
    // Returning to the same marker continues the existing attempt.
    pending_origin.observe(0x018003,900,64,pilots);loaded_origin.observe(0x018003,900,64,pilots);
    check(loaded_origin.gates().complete() && loaded_origin.save_state()==pending_origin.save_state());
    loaded_origin.observe(0x018003,1000,0,pilots);check(loaded_origin.gates().complete());
    auto failed_origin=authored();failed_origin.observe(0x018003,0,200,pilots);
    failed_origin.observe(0x018004,0,199,pilots);auto restored_failure=authored();
    restored_failure.load_state(failed_origin.save_state());restored_failure.observe(0x018003,900,300,pilots);
    check(restored_failure.gates().state().failed);
    AuthoredFlightGates moved_origin{0x018004,1000,{{100,0,0,10,10}},100};rejects_state(moved_origin,active_bytes);
    AuthoredFlightGates changed_wait{0x018003,1001,{{100,0,0,10,10}},100};rejects_state(changed_wait,active_bytes);
    for(std::size_t size=0;size<active_bytes.size();++size)
        rejects_state(loaded_origin,std::vector<std::uint8_t>(active_bytes.begin(),active_bytes.begin()+size));
    corrupt=active_bytes;corrupt.push_back(0);rejects_state(loaded_origin,corrupt);
    rejects([]{AuthoredFlightGates bad{0x018002,1000,{{100,0,0,10,10}},100};});
    rejects([]{AuthoredFlightGates bad{0x1008003,1000,{{100,0,0,10,10}},100};});
    rejects([]{AuthoredFlightGates bad{0x018003,100,{{100,0,0,10,10}},100};});
    using starfox::app::flight_gate_status;
    check(flight_gate_status(waiting)=="GATES READY 0/1");
    check(flight_gate_status(loaded_origin)=="GATES CLEAR 1/1");
    check(flight_gate_status(restored_failure)=="GATES MISSED 0/1");
    auto active_hud=authored();active_hud.load_state(active_bytes);
    const auto hud_before=active_hud.save_state();check(flight_gate_status(active_hud)=="GATES 0/1");
    check(active_hud.save_state()==hud_before);
    std::cout<<"Ordered flight gates: team ownership, rescue conjunction, swept edges, missed gates, discontinuity and state-copy continuation passed\n";
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
