#include "starfox/simulation/dockable_tank.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
#include <fstream>
#include <filesystem>
using namespace starfox::simulation;
#define check(ok) do {if(!(ok))throw std::runtime_error("tank check at line "+std::to_string(__LINE__));} while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}check(caught);}
DockPoint q(int x,int y,int z){return {x*256,y*256,z*256};}
TrigTables trig_fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i){auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));bytes[512+i*2]=bits;bytes[513+i*2]=bits>>8;}
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}
int main(int argc,char** argv) try {
    check(argc==1 || argc==2);
    const auto trig=trig_fixture();DockSite a{{10,DockBodyKind::tank,150}},b;
    a.position={-256,-32,0};a.half_extent={64,32,64};a.socket_offset={0,-48,0};a.egress_offset={0,-128,0};a.capture_half_extent=32;
    b=a;b.body.id=20;b.position[0]=256;
    const std::array<DockPoint,2> spawn{q(-256,-160,0),q(256,-160,0)};
    DockableTanks tanks{DockableWorld({a,b},{},spawn)};
    std::array<TankControls,2> input{};input[0].transform=input[1].transform=true;
    auto result=tanks.tick(input,{q(-256,-80,0),q(256,-80,0)},{10,20},trig);
    check(result[0].ownership==DockingResult::docked && result[1].ownership==DockingResult::docked);
    input={};input[0].throttle=1;input[0].turret=-1;input[1].steering=1;input[1].elevation=-1;
    for(unsigned n=0;n<12;++n)tanks.tick(input,tanks.world().cores(),{},trig);
    check(tanks.world().body_positions()[0][2]>0 && tanks.world().body_positions()[1]==q(256,-32,0));
    check(tanks.drives()[0].hull_yaw==0 && tanks.drives()[0].turret_yaw!=0);
    check(tanks.drives()[1].hull_yaw!=0 && tanks.drives()[1].turret_yaw==0 && tanks.drives()[1].gun_pitch<0);
    check(tanks.drives()[1].left_track!=tanks.drives()[1].right_track);
    input={};const auto speed=tanks.drives()[0].speed;tanks.tick(input,tanks.world().cores(),{},trig);
    check(tanks.drives()[0].speed==speed-128); // Inertia, not immediate walker stop.
    input[0].brake=true;for(unsigned n=0;n<4;++n)tanks.tick(input,tanks.world().cores(),{},trig);check(!tanks.drives()[0].speed);
    input={};input[0].throttle=-1;for(unsigned n=0;n<12;++n)tanks.tick(input,tanks.world().cores(),{},trig);check(tanks.drives()[0].speed==-8*256);
    input[0].throttle=1;input[0].boost=true;
    for(unsigned n=0;n<16;++n)tanks.tick(input,tanks.world().cores(),{},trig);
    check(tanks.drives()[0].speed>0 && tanks.drives()[0].boost_energy<40);
    const auto paused=tanks.save_state();input[0].transform=true;tanks.tick(input,tanks.world().cores(),{},trig,true);check(tanks.save_state()==paused);
    input[0].transform=false;
    DockableTanks resumed{DockableWorld({a,b},{},spawn)};resumed.load_state(paused);
    for(unsigned n=0;n<80;++n) {
        input[0].steering=n%3?1:-1;input[1].turret=1;input[1].elevation=1;
        tanks.tick(input,tanks.world().cores(),{},trig);resumed.tick(input,resumed.world().cores(),{},trig);
        if(n%3==0)resumed.tick(input,resumed.world().cores(),{},trig,true);
        check(tanks.save_state()==resumed.save_state());
    }
    check(tanks.drives()[1].gun_pitch==4096);
    input={};input[0].connected=false;tanks.tick(input,tanks.world().cores(),{},trig);check(!tanks.drives()[0].speed);
    input[0].connected=true;input[0].transform=true;tanks.tick(input,tanks.world().cores(),{},trig);
    check(tanks.world().ownership().cores[0].body==10); // Reconnect-held action is suppressed.
    input[0].transform=false;tanks.tick(input,tanks.world().cores(),{},trig);
    tanks.damage_body(10,23);const auto parked=tanks.world().body_positions()[0];const auto turret=tanks.drives()[0].turret_yaw;
    input[0].transform=true;result=tanks.tick(input,tanks.world().cores(),{},trig);
    check(result[0].ownership==DockingResult::ejected && !tanks.drives()[0].speed);
    input[0].transform=false;tanks.tick(input,tanks.world().cores(),{},trig);
    auto ends=tanks.world().cores();ends[0]=parked;ends[0][1]+=a.socket_offset[1]*256;input[0].transform=true;
    result=tanks.tick(input,ends,{10,0},trig);check(result[0].ownership==DockingResult::docked);
    check(tanks.world().body_positions()[0]==parked && tanks.world().ownership().bodies[0].health==127 && tanks.drives()[0].turret_yaw==turret);
    const auto saved=tanks.save_state();
    if(argc==2) {
        check(!std::filesystem::exists(argv[1]));std::ofstream out(argv[1],std::ios::binary);
        out.write(reinterpret_cast<const char*>(saved.data()),saved.size());out.close();check(bool(out));
    }
    for(std::size_t n=0;n<saved.size();++n){rejects([&]{tanks.load_state(std::span(saved).first(n));});check(tanks.save_state()==saved);}
    auto corrupt=saved;corrupt.push_back(0);rejects([&]{tanks.load_state(corrupt);});check(tanks.save_state()==saved);
    auto changed=a;changed.body.maximum_health=151;DockableTanks incompatible{DockableWorld({changed,b},{},spawn)};
    rejects([&]{incompatible.load_state(saved);});
    tanks.damage_body(10,999);input={};tanks.tick(input,tanks.world().cores(),{},trig);
    check(!tanks.world().ownership().cores[0].body && tanks.world().ownership().cores[0].health==100);
    check(tanks.world().ownership().cores[1].body==20);
    tanks.damage_core(1,999);check(!tanks.world().ownership().cores[1].body && !tanks.drives()[1].speed);
    check(tanks.revive_core(1,spawn[1]));check(tanks.world().ownership().bodies[1].health==150);
    // A wall blocks the whole tank; boost cannot tunnel or advance its tracks.
    ArenaInterior wall{{{1,{-340,-80,80},{-172,0,100}}}};
    DockableTanks blocked{DockableWorld({a,b},wall,spawn)};
    input={};input[0].transform=true;blocked.tick(input,{q(-256,-80,0),spawn[1]},{10,0},trig);
    input={};input[0].throttle=1;input[0].boost=true;
    for(unsigned n=0;n<25;++n)result=blocked.tick(input,blocked.world().cores(),{},trig);
    check(result[0].clearance==DockClearance::blocked && !blocked.drives()[0].speed && blocked.world().body_positions()[0][2]<=16*256);
    const auto tracks=blocked.drives()[0].left_track;blocked.tick(input,blocked.world().cores(),{},trig);check(blocked.drives()[0].left_track==tracks);
    // Support includes a raised grid vertex inside an off-centre footprint.
    ArenaTerrain hill;hill.elevations[40]=128;
    check(tank_support_y(hill,q(20,0,20),{64,32,64})==-128*256);
    auto hill_site=a;hill_site.position={0,-160,0};
    const std::array<DockPoint,2> elevated{q(0,-288,0),q(256,-288,0)};
    DockableTanks slope{DockableWorld({hill_site},{},elevated),hill};
    input={};input[0].transform=true;slope.tick(input,{q(0,-208,0),elevated[1]},{10,0},trig);input={};input[0].throttle=1;
    for(unsigned n=0;n<40;++n){slope.tick(input,slope.world().cores(),{},trig);const auto pos=slope.world().body_positions()[0];check(pos[1]==tank_support_y(hill,pos,hill_site.half_extent)-32*256);}
    rejects([&]{resumed.load_state(slope.save_state());});
    // Boost may approach a steep ramp, but never bypass the per-tick climb cap.
    ArenaTerrain steep;for(unsigned z=5;z<9;++z)for(unsigned x=0;x<9;++x)steep.elevations[z*9+x]=512;
    auto ramp_site=a;ramp_site.position[2]=-80;
    const std::array<DockPoint,2> ramp_spawn{q(-256,-160,-80),q(256,-160,-80)};
    DockableTanks ramp{DockableWorld({ramp_site},{},ramp_spawn),steep};
    input={};input[0].transform=true;ramp.tick(input,{q(-256,-80,-80),ramp_spawn[1]},{10,0},trig);
    input={};input[0].throttle=1;input[0].boost=true;unsigned climb_stops{};
    for(unsigned n=0;n<100;++n) {
        const auto from=ramp.world().body_positions()[0];ramp.tick(input,ramp.world().cores(),{},trig);const auto to=ramp.world().body_positions()[0];
        check(std::abs(to[1]-from[1])<=8*256);
        if(to==from && !ramp.drives()[0].speed)++climb_stops;
    }
    check(climb_stops && ramp.world().body_positions()[0][1]<-32*256);
    // A low roof blocks ejection even after armor destruction. Ownership and
    // core health remain intact until a geometry adapter can provide an exit.
    ArenaInterior roof{{{1,{-340,-170,-60},{-172,-160,60}}}};
    const std::array<DockPoint,2> roof_spawn{q(-256,-112,-100),q(256,-160,0)};
    DockableTanks trapped{DockableWorld({a,b},roof,roof_spawn)};
    input={};input[0].transform=true;trapped.tick(input,{q(-256,-80,0),roof_spawn[1]},{10,0},trig);
    check(trapped.world().ownership().cores[0].body==10);
    input={};trapped.tick(input,trapped.world().cores(),{},trig);input[0].transform=true;
    result=trapped.tick(input,trapped.world().cores(),{},trig);
    check(result[0].clearance==DockClearance::blocked && trapped.world().ownership().cores[0].body==10);
    trapped.damage_body(10,999);input[0].connected=false;result=trapped.tick(input,trapped.world().cores(),{},trig);
    check(result[0].clearance==DockClearance::blocked && trapped.world().ownership().cores[0].body==10 && trapped.world().ownership().cores[0].health==100);

    auto mech=a;mech.body.kind=DockBodyKind::mech;rejects([&]{DockableTanks wrong{DockableWorld({mech,b},{},spawn)};});
    std::cout<<"tank controls: independent tracks/turret, inertia/brake/reverse, boost, hull support, collision, dock/eject/damage and saved continuation passed\n";
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
