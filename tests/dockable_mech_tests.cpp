#include "starfox/simulation/dockable_mech.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
using namespace starfox::simulation;
void check(bool ok){if(!ok)throw std::runtime_error("mech controls check failed");}
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}check(caught);}
DockPoint q(int x,int y,int z){return {x*256,y*256,z*256};}
TrigTables trig_fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i){auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));bytes[512+i*2]=bits;bytes[513+i*2]=bits>>8;}
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}
int main() {
    const auto trig=trig_fixture();DockSite a{{10,DockBodyKind::mech,150}},b{{20,DockBodyKind::mech,150}};
    a.position={0,-32,0};b.position={256,-32,0};
    const std::array<DockPoint,2> spawn{q(0,-160,0),q(256,-160,0)};
    DockableMechs mechs{DockableWorld({a,b},{},spawn)};
    std::array<AllRangeControls,2> input{};input[0].transform=input[1].transform=true;
    auto result=mechs.tick(input,{q(0,-80,0),q(256,-80,0)},{10,20},trig);
    check(result[0].ownership==DockingResult::docked && result[1].ownership==DockingResult::docked);
    // Holding the same transform press cannot eject; both bodies drive separately.
    input[0].pitch=-1;input[1].pitch=-1;input[1].yaw=1;
    for(unsigned n=0;n<12;++n)mechs.tick(input,mechs.world().cores(),{},trig);
    check(mechs.world().ownership().cores[0].body==10 && mechs.world().ownership().cores[1].body==20);
    check(mechs.world().body_positions()[0][2]>0 && mechs.world().body_positions()[1][0]>256*256);
    check(mechs.drives()[0].yaw!=mechs.drives()[1].yaw);
    DockableMechs resumed{DockableWorld({a,b},{},spawn)};resumed.load_state(mechs.save_state());
    resumed.tick(input,resumed.world().cores(),{},trig);check(resumed.world().ownership().cores[0].body==10);
    resumed.load_state(mechs.save_state());
    input[0].transform=input[1].transform=false;input[0].boost=true;
    for(unsigned n=0;n<12;++n){mechs.tick(input,mechs.world().cores(),{},trig);resumed.tick(input,resumed.world().cores(),{},trig);check(mechs.save_state()==resumed.save_state());}
    check(mechs.drives()[0].boost_energy<mechs.drives()[1].boost_energy);
    input[0].boost=false;input[0].brake=true;input[0].pitch=1;input[0].yaw=1;
    const auto stopped=mechs.world().body_positions()[0];mechs.tick(input,mechs.world().cores(),{},trig);
    check(mechs.world().body_positions()[0]==stopped && mechs.drives()[0].pitch>0 && mechs.drives()[0].speed==0);
    const auto paused=mechs.save_state();mechs.tick(input,mechs.world().cores(),{},trig,true);check(mechs.save_state()==paused);
    input[0].connected=false;mechs.tick(input,mechs.world().cores(),{},trig);check(mechs.world().body_positions()[0]==stopped);
    input[0].connected=true;input[0].transform=true;mechs.tick(input,mechs.world().cores(),{},trig);
    check(mechs.world().ownership().cores[0].body==10); // Reconnection held press suppressed.
    input[0].transform=false;mechs.tick(input,mechs.world().cores(),{},trig);
    input[0].transform=true;const auto parked=mechs.world().body_positions()[0];const auto heading=mechs.drives()[0].yaw;
    result=mechs.tick(input,mechs.world().cores(),{},trig);check(result[0].ownership==DockingResult::ejected && mechs.drives()[0].speed==0);
    input[0].transform=false;mechs.tick(input,mechs.world().cores(),{},trig);
    auto socket=parked;socket[1]-=48*256;auto ends=mechs.world().cores();ends[0]=socket;input[0].transform=true;
    result=mechs.tick(input,ends,{10,0},trig);check(result[0].ownership==DockingResult::docked && mechs.drives()[0].yaw==heading);
    const auto saved=mechs.save_state();
    for(std::size_t n=0;n<saved.size();++n){rejects([&]{mechs.load_state(std::span(saved).first(n));});check(mechs.save_state()==saved);}
    auto broken=saved;broken.push_back(0);rejects([&]{mechs.load_state(broken);});check(mechs.save_state()==saved);
    broken=saved;broken[broken.size()-5]=41;rejects([&]{mechs.load_state(broken);});check(mechs.save_state()==saved);
    broken=saved;broken[broken.size()-4]=1;broken[broken.size()-2]=0;
    rejects([&]{mechs.load_state(broken);});check(mechs.save_state()==saved);
    mechs.damage_core(0,999);check(!mechs.world().ownership().cores[0].body && mechs.drives()[0].speed==0);
    // Terrain contact comes from the exact existing source-tick ground routine.
    ArenaTerrain slope;for(unsigned z=0;z<9;++z)for(unsigned x=0;x<9;++x)slope.elevations[z*9+x]=z*16;
    DockSite hill=a;hill.position[1]=slope.surface_y(0,0)/256-32;
    std::array<DockPoint,2> hill_spawn{q(0,hill.position[1]-128,0),q(256,hill.position[1]-128,0)};
    DockableMechs climbing{DockableWorld({hill},{},hill_spawn),slope};
    input={};input[0].transform=true;auto hill_socket=q(0,hill.position[1]-48,0);
    climbing.tick(input,{hill_socket,hill_spawn[1]},{10,0},trig);input[0].transform=false;input[0].pitch=-1;
    for(unsigned n=0;n<30;++n){climbing.tick(input,climbing.world().cores(),{},trig);const auto pos=climbing.world().body_positions()[0];check(pos[1]==slope.surface_y(pos[0],pos[2])-32*256);}
    check(climbing.world().body_positions()[0][1]<hill.position[1]*256);
    rejects([&]{resumed.load_state(climbing.save_state());});
    ArenaInterior wall{{{1,{-40,-40,40},{40,0,60}}}};
    DockableMechs blocked{DockableWorld({a},wall,spawn)};
    input={};input[0].transform=true;blocked.tick(input,{q(0,-80,0),spawn[1]},{10,0},trig);
    input[0].transform=false;input[0].pitch=-1;
    for(unsigned n=0;n<12;++n)result=blocked.tick(input,blocked.world().cores(),{},trig);
    check(result[0].clearance==DockClearance::blocked && blocked.drives()[0].speed==0);
    check(blocked.world().body_positions()[0][2]<=8*256);
    // A chassis-specific controller must not silently turn a tank into a walker.
    auto tank=a;tank.body.kind=DockBodyKind::tank;rejects([&]{DockableMechs invalid{DockableWorld({tank},{},spawn)};});
    std::cout<<"mech controls: independent drive/aim/boost, edges/reconnect, park/redock, terrain and save continuation passed\n";
}
