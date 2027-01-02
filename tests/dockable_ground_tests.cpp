#include "starfox/simulation/dockable_ground.hpp"
#include "starfox/simulation/dockable_mech.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
using namespace starfox::simulation;
#define check(ok) do {if(!(ok))throw std::runtime_error("mixed ground check at line "+std::to_string(__LINE__));} while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}check(caught);}
DockPoint q(int x,int y,int z){return {x*256,y*256,z*256};}
TrigTables trig_fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i){auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));bytes[512+i*2]=bits;bytes[513+i*2]=bits>>8;}
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}
DockSite site(unsigned id,DockBodyKind kind,int x,int z=0) {
    DockSite s{{id,kind,150}};s.position={x,-32,z};s.half_extent={kind==DockBodyKind::tank?64:32,32,kind==DockBodyKind::tank?64:32};
    s.socket_offset={0,-48,0};s.egress_offset={0,-128,0};s.capture_half_extent=32;return s;
}
int main() try {
    const auto trig=trig_fixture();
    for(unsigned tank=0;tank<2;++tank) {
        const std::vector<DockSite> sites{site(10,tank==0?DockBodyKind::tank:DockBodyKind::mech,-256),site(20,tank==1?DockBodyKind::tank:DockBodyKind::mech,256)};
        const std::array<DockPoint,2> spawn{q(-256,-160,0),q(256,-160,0)};
        DockableGroundVehicles mixed{DockableWorld(sites,{},spawn)};
        std::array<GroundControls,2> controls{};controls[0].movement.transform=controls[1].movement.transform=true;
        mixed.tick(controls,{q(-256,-80,0),q(256,-80,0)},{10,20},trig);
        check(mixed.world().ownership().cores[0].body==10 && mixed.world().ownership().cores[1].body==20);
        controls={};for(auto& c:controls){c.movement.pitch=-1;c.movement.boost=true;c.turret=-1;}
        mixed.tick(controls,mixed.world().cores(),{},trig);
        check(mixed.drives()[tank].speed==256 && mixed.drives()[1-tank].speed==2*256);
        check(mixed.drives()[tank].turret_yaw!=mixed.drives()[tank].hull_yaw);
        check(mixed.drives()[1-tank].turret_yaw==mixed.drives()[1-tank].hull_yaw);
        DockableGroundVehicles resumed{DockableWorld(sites,{},spawn)};resumed.load_state(mixed.save_state());
        for(unsigned n=0;n<80;++n) {
            controls[0].movement.yaw=1;controls[1].movement.yaw=-1;
            mixed.tick(controls,mixed.world().cores(),{},trig);resumed.tick(controls,resumed.world().cores(),{},trig);
            if(n%4==0)resumed.tick(controls,resumed.world().cores(),{},trig,true);
            check(mixed.save_state()==resumed.save_state());
            const auto& positions=mixed.world().body_positions();
            bool separate=false;for(unsigned a=0;a<3;++a)separate|=std::abs(positions[0][a]-positions[1][a])>=(sites[0].half_extent[a]+sites[1].half_extent[a])*256;
            check(separate);
        }
        mixed.damage_body(10,17);mixed.damage_body(20,29);
        const auto parked=mixed.world().body_positions();const auto heading=mixed.drives();
        controls={};controls[0].movement.transform=controls[1].movement.transform=true;
        mixed.tick(controls,mixed.world().cores(),{},trig);
        check(!mixed.world().ownership().cores[0].body && !mixed.world().ownership().cores[1].body);
        controls={};bool arrived=false;
        for(unsigned n=0;n<40 && !arrived;++n) {
            auto ends=mixed.world().cores();arrived=true;
            for(unsigned p=0;p<2;++p)for(unsigned a=0;a<3;++a) {
                const auto target=parked[1-p][a]+sites[1-p].egress_offset[a]*256;
                ends[p][a]+=std::clamp(target-ends[p][a],-128*256,128*256);arrived&=ends[p][a]==target;
            }
            mixed.tick(controls,ends,{},trig);
        }
        check(arrived);auto ends=mixed.world().cores();
        for(unsigned p=0;p<2;++p){controls[p].movement.transform=true;for(unsigned a=0;a<3;++a)ends[p][a]=parked[1-p][a]+sites[1-p].socket_offset[a]*256;}
        mixed.tick(controls,ends,{20,10},trig);
        check(mixed.world().ownership().cores[0].body==20 && mixed.world().ownership().cores[1].body==10);
        check(mixed.world().body_positions()==parked && mixed.world().ownership().bodies[0].health==133 && mixed.world().ownership().bodies[1].health==121);
        check(mixed.drives()[tank].turret_yaw==heading[tank].turret_yaw);
        controls={};for(auto& c:controls){c.movement.pitch=-1;c.turret=1;}
        mixed.tick(controls,mixed.world().cores(),{},trig);
        check(mixed.drives()[tank].turret_yaw==static_cast<std::uint16_t>(heading[tank].turret_yaw+1024));
        check(mixed.drives()[1-tank].turret_yaw==mixed.drives()[1-tank].hull_yaw);
        const auto saved=mixed.save_state();
        for(std::size_t n=0;n<saved.size();++n){rejects([&]{mixed.load_state(std::span(saved).first(n));});check(mixed.save_state()==saved);}
        auto changed=sites;changed[0].body.kind=changed[0].body.kind==DockBodyKind::tank?DockBodyKind::mech:DockBodyKind::tank;
        DockableGroundVehicles incompatible{DockableWorld(changed,{},spawn)};rejects([&]{incompatible.load_state(saved);});
        mixed.damage_body(10,999);controls={};mixed.tick(controls,mixed.world().cores(),{},trig);
        check(!mixed.world().ownership().cores[1].body && mixed.world().ownership().cores[0].body==20);
    }
    // The same mixed registry arbitrates competition and cross-type blocking.
    {
        const auto mech=site(10,DockBodyKind::mech,0,-192),tank=site(20,DockBodyKind::tank,0);
        const std::array<DockPoint,2> spawn{q(0,-160,-192),q(0,-160,0)};
        DockableGroundVehicles mixed{DockableWorld({mech,tank},{},spawn)};
        std::array<GroundControls,2> controls{};controls[0].movement.transform=controls[1].movement.transform=true;
        mixed.tick(controls,{q(0,-80,-192),q(0,-80,0)},{10,20},trig);controls={};controls[0].movement.pitch=-1;
        std::array<DockWorldResult,2> result{};
        for(unsigned n=0;n<40;++n)result=mixed.tick(controls,mixed.world().cores(),{},trig);
        check(result[0].clearance==DockClearance::blocked && mixed.world().body_positions()[0][2]<=-96*256);
        controls={};controls[1].movement.pitch=1;
        for(unsigned n=0;n<40;++n)result=mixed.tick(controls,mixed.world().cores(),{},trig);
        check(result[1].clearance==DockClearance::blocked && !mixed.drives()[1].speed);
        DockableGroundVehicles contest{DockableWorld({site(10,DockBodyKind::mech,256),tank},{},{q(-16,-160,0),q(16,-160,0)})};
        controls={};controls[0].movement.transform=controls[1].movement.transform=true;
        contest.tick(controls,{q(0,-80,0),q(0,-80,0)},{20,20},trig);
        check(contest.world().ownership().cores[0].body==20 && !contest.world().ownership().cores[1].body);
    }
    // Shared handling keeps the established mech policy exactly, rather than
    // making a mech inherit tank inertia, turret independence or track phases.
    {
        const std::vector<DockSite> sites{site(10,DockBodyKind::mech,-256),site(20,DockBodyKind::mech,256)};
        const std::array<DockPoint,2> spawn{q(-256,-160,0),q(256,-160,0)};
        DockableMechs old{DockableWorld(sites,{},spawn)};DockableGroundVehicles shared{DockableWorld(sites,{},spawn)};
        std::array<AllRangeControls,2> controls{};controls[0].transform=controls[1].transform=true;
        for(unsigned n=0;n<80;++n) {
            if(n){controls[0].transform=controls[1].transform=false;controls[0].pitch=-1;controls[1].pitch=1;controls[0].yaw=1;controls[1].yaw=-1;controls[1].brake=n>40;}
            std::array<GroundControls,2> input{};input[0].movement=controls[0];input[1].movement=controls[1];
            const auto ends=n?old.world().cores():std::array<DockPoint,2>{q(-256,-80,0),q(256,-80,0)};
            old.tick(controls,ends,{10,20},trig);shared.tick(input,ends,{10,20},trig);
            check(old.world().save_state()==shared.world().save_state());
            for(unsigned p=0;p<2;++p)check(old.drives()[p].yaw==shared.drives()[p].hull_yaw && old.drives()[p].pitch==shared.drives()[p].gun_pitch
                && old.drives()[p].speed==shared.drives()[p].speed && old.drives()[p].boost_energy==shared.drives()[p].boost_energy);
        }
    }
    std::cout<<"mixed ground: both player/type assignments, shared collisions/arbitration, cross-type redock, damage, saved continuation and legacy mech handling passed\n";
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
