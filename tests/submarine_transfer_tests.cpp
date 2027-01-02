#include "starfox/simulation/submarine_transfers.hpp"
#include <iostream>
#include <string>
using namespace starfox::simulation;
#define check(value) do{if(!(value))throw std::runtime_error("submarine transfer check line "+std::to_string(__LINE__));}while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}check(caught);}
WaterPoint q(WaterPoint p){for(auto& v:p)v*=256;return p;}
int main() try {
    const std::vector<DockBodyDefinition> bodies{{100,DockBodyKind::submarine,100},{200,DockBodyKind::submarine,100}};
    WaterTransferLane a{10,100,2,{{-96,256,0},{-96,64,64},{-96,-128,128}},12};
    auto b=a;b.id=20;b.body=200;for(auto& p:b.points)p[0]=96;
    auto make=[&]{return SubmarineTransfers(bodies,{a,b},{},0);};
    auto game=make();
    std::array<SubmarineTransferRequest,2> descent{{{{10,2,q(a.points.back()),true},true},{{20,2,q(b.points.back()),true},true}}};
    auto idle=game.save_state();game.tick(descent,true);check(game.save_state()==idle);
    auto result=game.tick(descent);check(result[0].ownership==DockingResult::docked && result[1].ownership==DockingResult::docked);
    check(game.layer(0)==WaterLayer::sealed && game.layer(1)==WaterLayer::sealed);
    game.damage_body(100,17);game.damage_core(0,9);
    const auto starting=game.save_state();
    for(unsigned tick=0;tick<24;++tick) {
        auto saved=game.save_state();auto resumed=make();resumed.load_state(saved);
        std::array<SubmarineTransferRequest,2> disconnected{};disconnected[0].connected=false;
        result=game.tick(disconnected);resumed.tick(disconnected);check(game.save_state()==resumed.save_state());
        if(tick<23)check(!result[0].arrival);else check(result[0].arrival==q(a.points.front()));
    }
    check(game.layer(0)==WaterLayer::lower && game.layer(1)==WaterLayer::lower);
    check(game.ownership().ticks==25 && game.ownership().cores[0].health==91 && game.ownership().bodies[0].health==83);
    std::array<SubmarineTransferRequest,2> ascent{};ascent[0]={{10,2,q(a.points.front()),false},true};
    check(game.tick(ascent)[0].transfer==WaterTransferResult::started);
    check(game.layer(1)==WaterLayer::lower);
    for(unsigned i=0;i<24;++i)result=game.tick();
    check(result[0].arrival==q(a.points.back()) && result[0].ownership==DockingResult::ejected);
    check(game.layer(0)==WaterLayer::upper && game.ownership().cores[0].body==0 && game.ownership().cores[1].body==200);
    descent[1]={};game.tick(descent);
    for(unsigned i=0;i<24;++i)game.tick();
    check(game.ownership().bodies[0].health==83 && game.ownership().cores[0].health==91); // no redock healing
    // Destruction at each descent tick retraces exactly to air, without a jump.
    for(unsigned destroyed_at=0;destroyed_at<24;++destroyed_at) {
        auto wreck=make();wreck.tick(descent);
        for(unsigned i=0;i<destroyed_at;++i)wreck.tick();
        const auto before=wreck.transfers().position(0);wreck.damage_body(100,100);
        check(wreck.transfers().position(0)==before && !wreck.transfers().state()[0].descending);
        auto restored=make();restored.load_state(wreck.save_state());
        for(unsigned i=0;i<25;++i){wreck.tick();restored.tick();check(wreck.save_state()==restored.save_state());}
        check(wreck.layer(0)==WaterLayer::upper && !wreck.ownership().cores[0].body && wreck.ownership().cores[0].health==100);
        check(wreck.tick(descent)[0].ownership==DockingResult::unavailable);
    }
    // A lower wreck requires a valid current segment/path; it cannot teleport.
    game.damage_body(100,100);auto held=game.tick();check(held[0].recovery_required && game.layer(0)==WaterLayer::lower);
    ascent[0].activate=false;ascent[0].connected=false;ascent[0].path.position[0]++;
    check(game.tick(ascent)[0].transfer==WaterTransferResult::wrong_position && game.layer(0)==WaterLayer::lower);
    ascent[0].path.position[0]--;check(game.tick(ascent)[0].transfer==WaterTransferResult::started);
    for(unsigned i=0;i<24;++i)game.tick();check(game.layer(0)==WaterLayer::upper && game.layer(1)==WaterLayer::lower);
    // Death releases only that core/body; no second core is fabricated.
    auto death=make();descent[1]={{20,2,q(b.points.back()),true},true};
    death.tick(descent);death.damage_core(0,100);
    check(death.layer(0)==WaterLayer::dead && death.ownership().cores[0].body==0 && death.transfers().state()[0].lane==0);
    check(death.layer(1)==WaterLayer::sealed);auto dead_save=death.save_state();auto restored=make();restored.load_state(dead_save);
    check(restored.save_state()==dead_save);
    // Both lower bodies can be lost together and use independent recovery lanes.
    auto both_lost=make();both_lost.tick(descent);
    for(unsigned i=0;i<24;++i)both_lost.tick();
    both_lost.damage_body(100,100);both_lost.damage_body(200,100);
    std::array<SubmarineTransferRequest,2> recovery{{{{10,2,q(a.points.front()),false},false,false},{{20,2,q(b.points.front()),false},false,false}}};
    result=both_lost.tick(recovery);
    check(result[0].transfer==WaterTransferResult::started && result[1].transfer==WaterTransferResult::started);
    for(unsigned i=0;i<24;++i)both_lost.tick();
    check(both_lost.layer(0)==WaterLayer::upper && both_lost.layer(1)==WaterLayer::upper);
    check(!both_lost.ownership().bodies[0].health && !both_lost.ownership().bodies[1].health);
    auto only_p2=make();auto p2_requests=descent;p2_requests[0]={};only_p2.tick(p2_requests);
    for(unsigned i=0;i<24;++i)only_p2.tick();
    check(only_p2.layer(0)==WaterLayer::upper && only_p2.layer(1)==WaterLayer::lower);
    SubmarineTransfers single(bodies,{a,b},{},0,1);single.tick(descent);
    check(single.layer(0)==WaterLayer::sealed && single.layer(1)==WaterLayer::dead && single.ownership().cores[1].body==0);
    // Same body claims are deterministic; bad requests/restore are atomic.
    auto competing=make();descent[1]=descent[0];result=competing.tick(descent);
    check(result[0].ownership==DockingResult::docked && result[1].transfer==WaterTransferResult::busy);
    auto snapshot=competing.save_state();descent[1].path.lane=999;
    rejects([&]{competing.tick(descent);});check(competing.save_state()==snapshot);
    for(unsigned n=0;n<snapshot.size();++n) {
        rejects([&]{competing.load_state(std::span<const std::uint8_t>{snapshot}.first(n));});check(competing.save_state()==snapshot);
    }
    // Individually valid component states must still agree on the same owner.
    auto plain=DockableVehicles(bodies).save_state();starfox::state::Writer forged;
    forged(std::uint32_t{0x31425453},plain,competing.transfers().save_state());
    rejects([&]{competing.load_state(forged.bytes());});check(competing.save_state()==snapshot);
    auto changed=bodies;changed[0].kind=DockBodyKind::mech;
    rejects([&]{SubmarineTransfers bad(changed,{a,b},{},0);});
    rejects([&]{SubmarineTransfers bad(bodies,{a},{},0);});
    std::cout<<"Submarine ownership/layers: descent, ejection, no healing, every-tick wreck return, death, disconnect and atomic saves passed\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
