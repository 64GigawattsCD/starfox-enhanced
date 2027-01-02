#include "starfox/simulation/dockable_vehicles.hpp"
#include <iostream>
using namespace starfox::simulation;
void check(bool ok){if(!ok)throw std::runtime_error("dockable vehicle check failed");}
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::invalid_argument&){caught=true;}check(caught);}
int main() {
    const std::vector<DockBodyDefinition> layout{{30,DockBodyKind::submarine,200},{10,DockBodyKind::mech,150},{20,DockBodyKind::tank,300}};
    DockableVehicles team(layout);
    auto result=team.tick({{{10},{10}}});
    check(result[0]==DockingResult::docked && result[1]==DockingResult::occupied && team.occupant(10)==1);
    result=team.tick({{{0,true},{10}}});
    check(result[0]==DockingResult::ejected && result[1]==DockingResult::docked && team.occupant(10)==2);
    team.tick({{{30},{0,false,false}}});
    check(team.occupant(30)==1 && team.occupant(10)==2); // Mixed bodies and disconnected P2.
    const auto before=team.state();team.tick({{{0,true},{0,true}}},true);check(team.state()==before);
    result=team.tick({{{20},{0,true,false}}});
    check(result[0]==DockingResult::already_docked && result[1]==DockingResult::disconnected);
    team.damage_body(30,70);team.damage_core(0,17);
    team.tick({{{0,true},{}}});team.tick({{{30},{}}});
    check(team.state().cores[0].health==83 && team.state().bodies[2].health==130);
    // Layout storage order cannot alter arbitration or snapshot identity.
    auto sorted=layout;std::reverse(sorted.begin(),sorted.end());DockableVehicles resumed(sorted);
    resumed.load_state(team.save_state());check(resumed.state()==team.state());
    for(unsigned n=0;n<80;++n) {
        const std::array<DockingRequest,2> request{{{n%3==0?20u:30u,n%5==0},{10,n%7==0,n%4!=0}}};
        check(team.tick(request)==resumed.tick(request));check(team.state()==resumed.state());
    }
    // Wrecks keep a live core until geometry has approved emergency ejection.
    DockableVehicles wreck(layout);wreck.tick({{{10},{20}}});wreck.damage_body(10,99999);
    check(wreck.occupant(10)==1 && wreck.state().cores[0].health==100);
    wreck.tick({{{0,true},{}}});result=wreck.tick({{{10},{}}});
    check(result[0]==DockingResult::unavailable && !wreck.occupant(10));
    wreck.damage_core(1,99999);check(!wreck.occupant(20) && wreck.state().bodies[1].health==300);
    result=wreck.tick({{{},{30}}});check(result[1]==DockingResult::unavailable);
    auto bad=team.state();const auto valid=bad;
    auto reject_restore=[&]{rejects([&]{team.restore(bad);});check(team.state()==valid);bad=valid;};
    bad.cores[0].body=10;bad.cores[1].body=10;reject_restore();
    bad.cores[0].body=999;reject_restore();
    bad.cores[0].health=0;bad.cores[0].body=10;reject_restore();
    bad.bodies[0].health=151;reject_restore();
    bad.bodies[0].id=999;reject_restore();
    bad.layout[0].kind=DockBodyKind::tank;reject_restore();
    bad.layout[0].maximum_health=151;reject_restore();
    bad.cores[0].enabled=false;reject_restore();
    const auto bytes=team.save_state();
    for(std::size_t size=0;size<bytes.size();++size) {
        bool rejected=false;try{team.load_state(std::span(bytes).first(size));}catch(const std::exception&){rejected=true;}
        check(rejected && team.state()==valid);
    }
    auto wrong=bytes;wrong[0]=2;
    for(unsigned variant=0;variant<3;++variant) {
        bool rejected=false;try{team.load_state(wrong);}catch(const std::exception&){rejected=true;}
        check(rejected && team.state()==valid);
        wrong=bytes;if(!variant)wrong.push_back(0);else wrong.resize(1025);
    }
    DockableVehicles solo(layout,1);result=solo.tick({{{20},{30}}});
    check(solo.occupant(20)==1 && result[1]==DockingResult::unavailable);
    auto invalid_solo=solo.state();invalid_solo.cores[1].enabled=true;rejects([&]{solo.restore(invalid_solo);});
    rejects([&]{solo.damage_core(1,1);});rejects([&]{solo.damage_body(999,1);});
    rejects([]{DockableVehicles x({});});rejects([&]{DockableVehicles x(layout,0);});
    rejects([]{DockableVehicles x({{1},{1}});});rejects([]{DockableVehicles x({{0}});});
    rejects([]{DockableVehicles x({{1,static_cast<DockBodyKind>(3)}});});
    rejects([]{DockableVehicles x({{1,DockBodyKind::mech,0}});});
    std::cout<<"dockable ownership: arbitration, mixed bodies, pause/disconnect, damage, restore passed\n";
}
