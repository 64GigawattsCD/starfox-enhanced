#include "starfox/simulation/submarine_motion.hpp"
#include <cmath>
#include <numbers>
#include <iostream>
#include <string>
using namespace starfox::simulation;
#define check(value) do{if(!(value))throw std::runtime_error("submarine motion check line "+std::to_string(__LINE__));}while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}check(caught);}
TrigTables trig_fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i){auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));bytes[512+i*2]=bits;bytes[513+i*2]=bits>>8;}
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}

int main() try {
    const auto trig=trig_fixture();const std::array<std::int32_t,3> spawn{0,300*256,0};
    SubmarineMotion a(spawn),b(spawn);
    for(unsigned tick=0;tick<100;++tick) {
        SubmarineControls input{1,static_cast<std::int8_t>(tick<32),static_cast<std::int8_t>(tick<50?1:-1),tick<60,false,true};
        a.tick(input,trig);b.tick(input,trig);check(a.save_state()==b.save_state());
        const auto saved=a.save_state();SubmarineMotion resumed(spawn);resumed.load_state(saved);
        for(unsigned n=0;n<4;++n)resumed.tick(input,trig,true);
        check(resumed.save_state()==saved);resumed.tick(input,trig);
        auto uninterrupted=a;uninterrupted.tick(input,trig);check(resumed.save_state()==uninterrupted.save_state());
    }
    check(a.state().yaw==16384 && a.state().position[0]>spawn[0]);
    SubmarineMotion neutral(spawn);for(unsigned i=0;i<20;++i)neutral.tick({},trig);
    check(neutral.state().vertical_speed==-128 && neutral.state().position[1]<spawn[1]);
    for(unsigned i=0;i<10;++i)neutral.tick({0,0,0,false,true},trig);
    const auto held=neutral.state().position;neutral.tick({0,0,0,false,true},trig);check(neutral.state().position==held);
    SubmarineMotion depth(spawn);
    for(unsigned i=0;i<300;++i)depth.tick({0,0,1},trig);
    check(depth.state().position[1]==(1024-48)*256 && depth.state().vertical_speed==0);
    for(unsigned i=0;i<300;++i)depth.tick({0,0,-1},trig);
    check(depth.state().position[1]==48*256 && depth.state().vertical_speed==0);
    SubmarineMotion power(spawn);
    for(unsigned i=0;i<100;++i)power.tick({1,0,0,true},trig);
    check(power.state().boost_energy==0 && power.state().speed==10*256);
    for(unsigned i=0;i<40;++i)power.tick({},trig);check(power.state().boost_energy==40);
    // Disconnected input becomes neutral coast/buoyancy, never stale steering.
    auto dis=power,coast=power;dis.tick({1,1,1,true,false,false},trig);coast.tick({},trig);
    check(dis.save_state()==coast.save_state());
    // Full hull sweep blocks a thin wall at boost speed, and depth stops at a roof.
    ArenaInterior walls{{{1,{-500,0,300},{500,1024,302}},{2,{-500,190,-500},{500,192,250}}}};
    SubmarineMotion collision(spawn,{},walls);
    for(unsigned i=0;i<150;++i)collision.tick({1,0,-1,true},trig);
    check(collision.state().position[2]<=236*256 && collision.state().position[1]>=240*256);
    check(collision.state().speed==0 && collision.state().vertical_speed==0);
    rejects([&]{SubmarineMotion embedded({0,300*256,300*256},{},walls);});
    auto invalid=a.state();invalid.position[1]=0;auto saved=a.save_state();
    rejects([&]{a.restore(invalid);});check(a.save_state()==saved);
    invalid=a.state();invalid.speed=50000;rejects([&]{a.restore(invalid);});
    for(unsigned n=0;n<saved.size();++n){rejects([&]{a.load_state(std::span<const std::uint8_t>{saved}.first(n));});check(a.save_state()==saved);}
    auto changed=SubmarineWaterBounds{};changed.maximum[1]=1100;SubmarineMotion other(spawn,changed);
    rejects([&]{other.load_state(saved);});
    invalid=a.state();invalid.ticks=UINT64_MAX;a.restore(invalid);saved=a.save_state();
    rejects([&]{a.tick({},trig);});check(a.save_state()==saved);
    std::cout<<"Submarine movement: depth/buoyancy, water boundaries, full-hull collision, boost, disconnect, pause and save continuation passed\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
