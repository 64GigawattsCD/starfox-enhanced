#include "starfox/simulation/water_transfer.hpp"
#include <iostream>
#include <string>
using namespace starfox::simulation;
#define check(value) do{if(!(value))throw std::runtime_error("water transfer check line "+std::to_string(__LINE__));}while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}check(caught);}
WaterPoint q(WaterPoint p){for(auto& v:p)v*=256;return p;}
int main() try {
    WaterTransferLane a{10,100,2,{{-96,256,0},{-96,64,64},{-96,-128,128}},12};
    auto b=a;b.id=20;b.body=200;for(auto& p:b.points)p[0]=96;
    auto make=[&]{return SealedCoreTransfers({b,a},{},0);};
    auto game=make();
    std::array<WaterTransferRequest,2> requests{{{10,2,q(a.points.front()),false},{20,2,q(b.points.back()),true}}};
    const auto idle=game.save_state();game.begin(requests,true);check(game.save_state()==idle);
    check(game.begin(requests)==(std::array{WaterTransferResult::started,WaterTransferResult::started}));
    check(game.sealed(0) && game.sealed(1));
    const auto initial=game.save_state();game.tick(true);check(game.save_state()==initial);
    rejects([&]{game.release(0);});
    std::vector<std::uint8_t> final_bytes;
    for(unsigned tick=1;tick<=24;++tick) {
        const auto previous=game.position(0);game.tick();
        check(game.position(0)[1]<previous[1]);
        check(game.position(1)[1]>q(b.points.back())[1]);
        auto resumed=make();resumed.load_state(game.save_state());
        for(unsigned future=tick;future<24;++future)resumed.tick();
        check(resumed.arrived(0) && resumed.arrived(1));
        check(resumed.position(0)==q(a.points.back()) && resumed.position(1)==q(b.points.front()));
        check(resumed.state()[0].lane==10 && resumed.state()[1].lane==20);
        if(final_bytes.empty())final_bytes=resumed.save_state();else check(resumed.save_state()==final_bytes);
    }
    check(game.arrived(0) && !game.sealed(0));
    const auto completed=game.save_state();game.tick();check(game.save_state()==completed);
    game.release(0);check(!game.sealed(0) && game.arrived(1));
    rejects([&]{game.position(0);});
    game.release(1);
    // Same-body arbitration is stable P1 first, with no partial invalid request.
    requests[1]=requests[0];check(game.begin(requests)==(std::array{WaterTransferResult::started,WaterTransferResult::busy}));
    auto snapshot=game.save_state();requests[1].lane=999;
    rejects([&]{game.begin(requests);});check(game.save_state()==snapshot);
    auto invalid=make();requests={};requests[0]={10,1,q(a.points.front()),false};
    check(invalid.begin(requests)[0]==WaterTransferResult::wrong_segment);
    requests[0].segment=2;requests[0].position[0]++;
    check(invalid.begin(requests)[0]==WaterTransferResult::wrong_position);
    check(!invalid.sealed(0));
    // Every truncated checkpoint and an invalid flag leave live progress intact.
    for(unsigned n=0;n<snapshot.size();++n) {
        rejects([&]{game.load_state(std::span<const std::uint8_t>{snapshot}.first(n));});
        check(game.save_state()==snapshot);
    }
    auto broken=snapshot;broken.back()=2;rejects([&]{game.load_state(broken);});check(game.save_state()==snapshot);
    broken=snapshot;broken.push_back(0);rejects([&]{game.load_state(broken);});
    broken=snapshot;broken[broken.size()-10]=255;broken[broken.size()-9]=255;
    rejects([&]{game.load_state(broken);});check(game.save_state()==snapshot);
    broken=snapshot;std::copy_n(broken.end()-14,7,broken.end()-7);
    rejects([&]{game.load_state(broken);});check(game.save_state()==snapshot);
    auto changed=a;changed.segment=3;
    SealedCoreTransfers different({changed,b},{},0);rejects([&]{different.load_state(snapshot);});
    ArenaInterior wall{{{1,{-120,0,30},{-70,40,80}}}};
    rejects([&]{SealedCoreTransfers blocked({a,b},wall,0);});
    changed=a;changed.points.back()[1]=0;rejects([&]{SealedCoreTransfers bad({changed},{},0);});
    changed=a;changed.ticks_per_leg=1;rejects([&]{SealedCoreTransfers bad({changed},{},0);});
    changed=a;changed.points[1][1]=300;rejects([&]{SealedCoreTransfers bad({changed},{},0);});
    // Distinct bodies with overlapping ascent corridors cannot overlap cores.
    changed=a;changed.id=30;changed.body=300;
    SealedCoreTransfers crossing({a,changed},{},0);
    requests={WaterTransferRequest{10,2,q(a.points.front()),false},WaterTransferRequest{30,2,q(changed.points.front()),false}};
    check(crossing.begin(requests)[1]==WaterTransferResult::busy);
    // P2 alone works; authoring order does not change checkpoint identity.
    auto p2=make();requests={};requests[1]={20,2,q(b.points.front()),false};
    check(p2.begin(requests)[1]==WaterTransferResult::started);
    for(unsigned i=0;i<12;++i)p2.tick();
    SealedCoreTransfers ordered({a,b},{},0);ordered.load_state(p2.save_state());check(ordered.save_state()==p2.save_state());
    std::cout<<"Sealed ascent/descent: independent pilots, swept clearance, arbitration, pause, layout binding and every-tick continuation passed\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
