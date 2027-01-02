#include "starfox/simulation/all_range.hpp"
#include "starfox/input/all_range_controls.hpp"
#include "starfox/timing/fixed_step.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

using namespace starfox::simulation;
namespace {
void require(bool value, const char* message) {
    if (!value) { std::cerr << "FAILED: " << message << '\n'; std::exit(1); }
}
template<class Function> void rejects(Function function) {
    bool rejected = false;
    try { function(); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "invalid state/configuration accepted");
}

// Mathematical fixture only: no cartridge or private game data needed in CI.
TrigTables test_trig() {
    std::vector<std::uint8_t> bytes(0x8000);
    for (unsigned index = 0; index < 256; ++index) {
        const auto value = static_cast<std::int16_t>(std::lround(
            32767 * std::sin(2 * std::numbers::pi * index / 256)));
        const auto bits = static_cast<std::uint16_t>(value);
        bytes[512 + index * 2] = static_cast<std::uint8_t>(bits);
        bytes[513 + index * 2] = static_cast<std::uint8_t>(bits >> 8);
    }
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},
        starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}

std::array<AllRangeControls, 2> replay(std::uint64_t tick) {
    std::array<AllRangeControls, 2> controls{};
    controls[0].yaw = tick % 120 < 60 ? 1 : -1;
    controls[1].yaw = tick % 80 < 40 ? -1 : 1;
    controls[0].pitch = tick % 50 < 20 ? -1 : 1;
    controls[1].pitch = tick % 70 < 30 ? 1 : -1;
    controls[0].boost = tick % 90 < 30;
    controls[1].brake = tick % 110 < 50;
    controls[1].connected = tick % 200 < 170;
    return controls;
}

void motion(const TrigTables& trig) {
    for (unsigned quadrant = 0; quadrant < 4; ++quadrant) {
        AllRangeFlight flight;
        auto state = flight.state();
        state.pilots[0].position = {0, -128 * 256, 0};
        state.pilots[0].yaw = static_cast<std::uint16_t>(quadrant * 16384);
        flight.restore(state);
        flight.tick({}, trig);
        const auto& point = flight.state().pilots[0].position;
        require(point[1] == -128 * 256, "level flight changed altitude");
        require((quadrant % 2 == 0 ? point[0] : point[2]) == 0, "cardinal drift");
        const auto forward = quadrant % 2 == 0 ? point[2] : point[0];
        require(quadrant < 2 ? forward > 6000 : forward < -6000, "heading direction wrong");
    }
    AllRangeFlight left, right;
    for (int tick = 0; tick < 100; ++tick) {
        auto a = replay(tick), b = a;
        b[1] = {};
        left.tick(a, trig); right.tick(b, trig);
        require(left.state().pilots[0] == right.state().pilots[0], "P2 input changed P1");
    }
    require(left.state().pilots[1] != right.state().pilots[1], "P2 has no independent movement");
    auto before = left.state();
    left.tick(replay(0), trig, true);
    require(left.state() == before, "pause advanced state");
    before.pilots[1].active = false;
    left.restore(before);
    left.tick(replay(0), trig);
    require(left.state().pilots[1] == before.pilots[1], "inactive pilot advanced");

    AllRangeFlight disconnected, neutral;
    auto input = replay(1);
    input[1].connected = false;
    auto clean = input; clean[1] = {};
    disconnected.tick(input, trig); neutral.tick(clean, trig);
    require(disconnected.state() == neutral.state(), "disconnection retained steering");
    AllRangeFlight solo(1);
    before = solo.state(); solo.tick(replay(1), trig);
    require(solo.state().pilots[1] == before.pilots[1], "solo advanced absent player");
}

void limits_and_restore(const TrigTables& trig) {
    rejects([] { AllRangeFlight invalid(0); });
    rejects([] { AllRangeFlight invalid(3); });
    rejects([] { AllRangeFlight invalid(2, {63, 256}); });
    rejects([] { AllRangeFlight invalid(2, {8193, 256}); });
    rejects([] { AllRangeFlight invalid(2, {64, 255}); });
    rejects([] { AllRangeFlight invalid(2, {64, 8193}); });
    AllRangeFlight flight(2, {64, 256});
    const auto initial = flight.state();
    for (int field = 0; field < 9; ++field) {
        auto bad = initial;
        auto& pilot = bad.pilots[1];
        switch (field) {
        case 0: pilot.position[0] = std::numeric_limits<std::int32_t>::max(); break;
        case 1: pilot.position[1] = 1; break;
        case 2: pilot.position[2] = std::numeric_limits<std::int32_t>::min(); break;
        case 3: pilot.pitch = 8193; break;
        case 4: pilot.bank = -4097; break;
        case 5: pilot.speed = 0; break;
        case 6: pilot.speed = 40 * 256 + 1; break;
        case 7: pilot.boost_energy = 41; break;
        case 8: pilot.position[1] = -256 * 256 - 1; break;
        }
        rejects([&] { flight.restore(bad); });
        require(flight.state() == initial, "rejected restore mutated live state");
    }
    AllRangeFlight solo(1);
    rejects([&] { solo.restore(initial); });
    auto edge = initial;
    edge.pilots[0].position = {64 * 256, -128 * 256, 64 * 256};
    edge.pilots[0].yaw = 8192;
    flight.restore(edge); flight.tick({}, trig);
    require(flight.state().pilots[0].yaw == 40960, "corner did not reflect both axes");
    flight.tick({}, trig);
    require(flight.state().pilots[0].position[0] < edge.pilots[0].position[0]
        && flight.state().pilots[0].position[2] < edge.pilots[0].position[2],
        "boundary response did not return inside arena");
    for (unsigned tick = 0; tick < 10000; ++tick) {
        flight.tick(replay(tick), trig);
        flight.restore(flight.state()); // invariants remain valid across many wall hits
    }
    auto saved = flight.state();
    AllRangeFlight restored(2, {64, 256}); restored.restore(saved);
    for (unsigned tick = 0; tick < 300; ++tick) {
        flight.tick(replay(tick), trig); restored.tick(replay(tick), trig);
    }
    require(flight.state() == restored.state(), "restored continuation diverged");
}

void energy(const TrigTables& trig) {
    AllRangeFlight flight;
    std::array<AllRangeControls, 2> controls{};
    controls[0].boost = true; controls[1].brake = true;
    for (int tick = 0; tick < 20; ++tick) flight.tick(controls, trig);
    require(flight.state().pilots[0].boost_energy == 0, "boost did not drain");
    require(flight.state().pilots[0].speed == 40 * 256, "boost speed wrong");
    require(flight.state().pilots[1].speed == 12 * 256, "braking speed wrong");
    flight.tick(controls, trig);
    require(flight.state().pilots[0].speed < 40 * 256, "empty boost stayed at maximum");
    for (int tick = 0; tick < 40; ++tick) flight.tick({}, trig);
    for (const auto& pilot : flight.state().pilots)
        require(pilot.boost_energy == 40 && pilot.speed == 24 * 256, "neutral did not recover");
    controls = {}; controls[0].boost = controls[0].brake = true;
    flight.tick(controls, trig);
    require(flight.state().pilots[0].speed == 24 * 256
        && flight.state().pilots[0].boost_energy == 40, "opposing speed inputs did not cancel");
}

void walkers(const TrigTables& trig) {
    AllRangeFlight moving,partner_reference;
    std::array<AllRangeControls,2> controls{};controls[0].transform=true;
    const auto start=moving.state();
    moving.tick(controls,trig,true);require(moving.state()==start,"paused transform changed state");
    for(unsigned tick=0;tick<10;++tick) {
        moving.tick(controls,trig);partner_reference.tick({},trig);
        require(moving.state().pilots[1]==partner_reference.state().pilots[1],"P1 transform changed P2");
    }
    auto pilot=moving.state().pilots[0];
    require(pilot.vehicle==ArenaVehicle::walker && pilot.position[1]==-24*256 && pilot.speed==0,
        "held transform failed to land or toggled again");
    moving.tick({},trig);controls={};controls[0].pitch=-1;
    for(unsigned tick=0;tick<10;++tick) moving.tick(controls,trig);
    require(moving.state().pilots[0].position[2]>pilot.position[2] && moving.state().pilots[0].speed==8*256,"walker forward motion wrong");
    controls[0].pitch=1;
    for(unsigned tick=0;tick<12;++tick) moving.tick(controls,trig);
    require(moving.state().pilots[0].speed==-8*256,"walker reverse motion wrong");
    controls[0].pitch=-1;controls[0].brake=true;pilot=moving.state().pilots[0];
    for(unsigned tick=0;tick<8;++tick) moving.tick(controls,trig);
    require(moving.state().pilots[0].position==pilot.position && moving.state().pilots[0].pitch==-2048,"planted walker aim moved feet");
    controls[0].connected=false;pilot=moving.state().pilots[0];moving.tick(controls,trig);
    require(moving.state().pilots[0].position==pilot.position,"disconnected walker moved from rest");
    controls={};controls[0].transform=true;
    for(unsigned tick=0;tick<7;++tick) moving.tick(controls,trig);
    require(moving.state().pilots[0].vehicle==ArenaVehicle::flight && moving.state().pilots[0].speed==12*256,
        "walker takeoff failed");
    const auto valid=moving.state();
    for(unsigned field=0;field<4;++field) {
        auto bad=valid;auto& p=bad.pilots[0];p.vehicle=ArenaVehicle::walker;p.position[1]=-24*256;p.speed=0;
        if(field==0)p.vehicle=static_cast<ArenaVehicle>(255);
        if(field==1)p.position[1]=0;
        if(field==2)p.speed=17*256;
        if(field==3)p.bank=1;
        rejects([&]{moving.restore(bad);});require(moving.state()==valid,"bad walker restore partially committed");
    }
    // Both pilots independently transform/turn/dash/aim over repeated wall hits.
    AllRangeFlight bounded(2,{64,256}),restored(2,{64,256});
    for(unsigned tick=0;tick<2000;++tick) {
        auto input=replay(tick);input[0].transform=tick%83==0;input[1].transform=tick%109==0;
        bounded.tick(input,trig);bounded.restore(bounded.state());
        if(tick==999)restored.restore(bounded.state());
        if(tick>999)restored.tick(input,trig);
    }
    require(restored.state()==bounded.state(),"mixed vehicle continuation diverged");
}


void terrain_motion(const TrigTables& trig) {
    ArenaTerrain terrain;
    for(unsigned z=0;z<9;++z)for(unsigned x=0;x<9;++x)
        terrain.elevations[z*9+x]=static_cast<std::uint16_t>(x*32+z*16);
    AllRangeFlight moving(2,{},terrain),partner(2,{},terrain);
    std::array<AllRangeControls,2> controls{};controls[0].transform=true;
    for(unsigned tick=0;tick<10;++tick) {
        moving.tick(controls,trig);partner.tick({},trig);
        require(moving.state().pilots[1]==partner.state().pilots[1],"terrain landing moved partner");
        moving.restore(moving.state());
    }
    auto p=moving.state().pilots[0];
    require(p.vehicle==ArenaVehicle::walker && p.position[1]==terrain.surface_y(p.position[0],p.position[2])-24*256,
        "landing ignored terrain");
    controls={};controls[0].pitch=-1;
    for(unsigned tick=0;tick<150;++tick) {
        moving.tick(controls,trig);p=moving.state().pilots[0];
        require(p.position[1]==terrain.surface_y(p.position[0],p.position[2])-24*256,"walker lost ground contact");
        moving.restore(moving.state());
    }
    const auto before=moving.state();moving.tick(controls,trig,true);
    require(moving.state()==before,"terrain pause advanced state");
    controls={};controls[0].transform=true;
    for(unsigned tick=0;tick<7;++tick)moving.tick(controls,trig);
    p=moving.state().pilots[0];
    require(p.vehicle==ArenaVehicle::flight && p.position[1]==terrain.surface_y(p.position[0],p.position[2])-128*256,
        "takeoff clearance ignored terrain");
    auto invalid=moving.state();invalid.terrain.elevations[0]=513;
    rejects([&]{moving.restore(invalid);});
    invalid=moving.state();invalid.pilots[0].position[1]=terrain.surface_y(p.position[0],p.position[2]);
    rejects([&]{moving.restore(invalid);});
    rejects([&]{AllRangeFlight bad(2,{64,2048},terrain);});
    rejects([&]{AllRangeFlight bad(2,{4096,256},terrain);});
    // Cross the peak with both endpoints below it. A flight must retain clearance.
    ArenaTerrain ridge;for(unsigned z=0;z<9;++z)ridge.elevations[z*9+4]=512;
    AllRangeFlight crossing(2,{},ridge);auto state=crossing.state();
    state.pilots[0].position={-10*256,-532*256,0};state.pilots[0].yaw=16384;
    crossing.restore(state);crossing.tick({},trig);
    require(crossing.state().pilots[0].position[1]<=-536*256,"flight tunneled through ridge clearance");
    // Mixed modes restore and continue on noncoplanar ground, including bounds.
    for(unsigned i=0;i<81;++i)terrain.elevations[i]=static_cast<std::uint16_t>((i*137+i*i*31)%513);
    AllRangeFlight varied(2,{},terrain),resumed;
    for(unsigned tick=0;tick<3000;++tick) {
        auto input=replay(tick);input[0].transform=tick%83==0;input[1].transform=tick%109==0;
        varied.tick(input,trig);varied.restore(varied.state());
        if(tick==1499)resumed.restore(varied.state());
        if(tick>1499)resumed.tick(input,trig);
    }
    require(varied.state()==resumed.state(),"terrain restored continuation diverged");
}

void interior_motion(const TrigTables& trig) {
    ArenaInterior wall{{{5,{-512,-512,200},{512,0,216}}}};
    AllRangeFlight flying(2,{}, {},wall);
    auto setup=flying.state();setup.pilots[1].yaw=32768;flying.restore(setup);
    for(unsigned i=0;i<30;++i)flying.tick({},trig);
    require(flying.state().pilots[0].position[2]==176*256 && flying.motions()[0].blocked[2],"flight crossed an interior wall");
    require(flying.state().pilots[1].position[2]<-500*256,"blocked pilot restrained partner");
    auto embedded=flying.state();embedded.pilots[0].position[2]=201*256;
    const auto preserved=flying.state();rejects([&]{flying.restore(embedded);});
    require(flying.state()==preserved,"failed interior restore mutated state");
    auto paused=flying.state();flying.tick({},trig,true);require(flying.state()==paused,"pause moved interior pilots");
    AllRangeFlight roof;
    setup=roof.state();setup.interior.solids={{1,{-100,-160,-100},{100,-80,100}}};
    for(auto& pilot:setup.pilots){pilot.vehicle=ArenaVehicle::walker;pilot.position[1]=-24*256;pilot.speed=0;}
    roof.restore(setup);
    std::array<AllRangeControls,2> input{};input[0].transform=true;input[0].brake=true;input[1].pitch=-1;
    roof.tick(input,trig);
    require(roof.state().pilots[0].vehicle==ArenaVehicle::walker && roof.state().pilots[0].transform_held,
        "takeoff entered a low roof or lost its input edge");
    for(unsigned i=0;i<40;++i)roof.tick(input,trig);
    require(roof.state().pilots[0].vehicle==ArenaVehicle::walker && roof.state().pilots[1].position[2]>124*256,
        "held denied takeoff repeated or partner could not leave room");
    input[1].transform=true;roof.tick(input,trig);input[1].transform=false;
    for(unsigned i=0;i<7;++i)roof.tick(input,trig);
    require(roof.state().pilots[1].vehicle==ArenaVehicle::flight,"takeoff remained blocked outside roof");
    auto illegal=setup;illegal.pilots[0].vehicle=ArenaVehicle::taking_off;illegal.pilots[0].position[1]=-40*256;
    rejects([&]{roof.restore(illegal);});
    for(bool raised:{false,true}) {
        ArenaTerrain terrain;if(raised)for(unsigned z=0;z<9;++z)for(unsigned x=0;x<9;++x)terrain.elevations[z*9+x]=x*16;
        AllRangeFlight walkers(2,{},terrain);
        auto initial=walkers.state();initial.interior.solids={{9,{0,-512,-1000},{16,0,1000}}};
        for(unsigned p=0;p<2;++p) {
            auto& pilot=initial.pilots[p];pilot.vehicle=ArenaVehicle::walker;pilot.speed=0;
            pilot.position={(p?200:-100)*256,0,-100*256};
            pilot.position[1]=terrain.surface_y(pilot.position[0],pilot.position[2])-24*256;
            pilot.yaw=p?32768:8192;
        }
        walkers.restore(initial);
        const auto controls=[](unsigned tick){std::array<AllRangeControls,2> in{};in[0].pitch=in[1].pitch=-1;in[0].yaw=tick>=120?1:0;return in;};
        for(unsigned i=0;i<200;++i) {
            const auto previous=walkers.state();walkers.tick(controls(i),trig);
            for(unsigned p=0;p<2;++p) {
                const auto& pilot=walkers.state().pilots[p];
                require(pilot.position[1]==terrain.surface_y(pilot.position[0],pilot.position[2])-24*256,
                    "interior sliding lost terrain standing height");
                auto from=previous.pilots[p].position;
                const auto& motion=walkers.motions()[p];
                require(motion.path_size && motion.path_size<=4 && motion.position==pilot.position,"pilot lost collision path");
                for(unsigned n=0;n<motion.path_size;++n) {
                    require(!initial.interior.sweep(from,motion.path[n],AllRangeFlight::body_half_extent,ArenaContactMode::enter),
                        "pilot movement path crossed interior geometry");
                    from=motion.path[n];
                }
            }
            AllRangeFlight validation;validation.restore(walkers.state());
        }
        require(walkers.state().pilots[0].position[0]<=-24*256,"walker slid through wall");
        for(unsigned fps:{30U,60U,120U,240U}) {
            AllRangeFlight timed;timed.restore(initial);starfox::timing::FixedStepClock clock;std::int64_t previous=0;
            for(unsigned frame=1;frame<=fps*10;++frame) {
                const auto now=std::int64_t{frame}*1000000000/fps;
                const auto batch=clock.advance(std::chrono::nanoseconds{now-previous});previous=now;
                for(unsigned step=0;step<batch.simulation_steps;++step)timed.tick(controls(static_cast<unsigned>(timed.state().ticks)),trig);
            }
            require(timed.state()==walkers.state(),"render cadence changed interior movement");
        }
    }
}
void cadence(const TrigTables& trig,ArenaShips ships={}) {
    AllRangeFlight reference{2,{}, {},{},ships};
    for (unsigned tick = 0; tick < 400; ++tick) reference.tick(replay(tick), trig);
    for (unsigned fps : {30, 60, 120, 240, 480}) {
        AllRangeFlight flight{2,{}, {},{},ships};
        starfox::timing::FixedStepClock clock;
        std::int64_t previous = 0;
        for (unsigned frame = 1; frame <= fps * 20; ++frame) {
            const auto now = std::int64_t{frame} * 1000000000 / fps;
            const auto batch = clock.advance(std::chrono::nanoseconds{now - previous});
            previous = now;
            for (unsigned step = 0; step < batch.simulation_steps; ++step)
                flight.tick(replay(flight.state().ticks), trig);
        }
        require(flight.state() == reference.state(), "presentation FPS changed flight state");
    }
    AllRangeFlight stalled{2,{}, {},{},ships};
    starfox::timing::FixedStepClock clock;
    for (unsigned frame = 0; frame < 100; ++frame) {
        const auto batch = clock.advance(std::chrono::milliseconds{200});
        for (unsigned step = 0; step < batch.simulation_steps; ++step)
            stalled.tick(replay(stalled.state().ticks), trig);
    }
    require(stalled.state() == reference.state(), "batched catch-up changed flight state");
}
void ship_classes(const TrigTables& trig) {
    const ArenaShips ships{ArenaShip::interceptor,ArenaShip::sentinel};
    AllRangeFlight flight{2,{}, {},{},ships};
    require(flight.state().pilots[0].speed==30*256 && flight.state().pilots[1].speed==20*256,"class cruise speeds missing");
    std::array<AllRangeControls,2> input{};for(auto& p:input){p.yaw=1;p.boost=true;}
    flight.tick(input,trig);
    require(flight.state().pilots[0].yaw==640 && flight.state().pilots[1].yaw==384,"class turns not independent");
    require(flight.state().pilots[0].boost_energy==37 && flight.state().pilots[1].boost_energy==38,"class boost costs missing");
    const auto before=flight.state();auto invalid=before;invalid.pilots[1].ship=static_cast<ArenaShip>(3);
    rejects([&]{flight.restore(invalid);});require(flight.state()==before,"invalid class changed live state");
    invalid=before;invalid.pilots[1].speed=40*256;rejects([&]{flight.restore(invalid);});
    auto walkers=before;for(auto& p:walkers.pilots){p.vehicle=ArenaVehicle::walker;p.position[1]=-24*256;p.speed=0;p.pitch=0;p.bank=0;p.yaw=0;}
    flight.restore(walkers);input={};for(auto& p:input){p.pitch=-1;p.yaw=1;}
    for(unsigned tick=0;tick<8;++tick)flight.tick(input,trig);
    require(flight.state().pilots[0].speed==6*256 && flight.state().pilots[1].speed==10*256,"class walker speeds missing");
    require(flight.state().pilots[0].yaw==8*768 && flight.state().pilots[1].yaw==8*1280,"class walker turns missing");
    input={};for(auto& p:input)p.transform=true;flight.tick(input,trig);input={};
    while(flight.state().pilots[0].vehicle!=ArenaVehicle::flight)flight.tick(input,trig);
    require(flight.state().pilots[0].speed==16*256 && flight.state().pilots[1].speed==8*256,"takeoff lost class speed");
    cadence(trig,ships);
}

}
int main() {
    using namespace starfox::input;
    const auto direction=all_range_controls(right|up|x);
    require(direction.yaw==1 && direction.pitch==-1 && direction.boost && !direction.brake,
        "desktop/replay button mapping changed");
    const auto opposite=all_range_controls(left|right|up|down|y);
    require(opposite.yaw==0 && opposite.pitch==0 && opposite.brake && !opposite.boost,
        "opposing mapped directions did not cancel");
    const auto trig = test_trig();
    require(all_range_controls(a).transform,"transform button mapping missing");
    motion(trig); limits_and_restore(trig); energy(trig); walkers(trig); terrain_motion(trig); interior_motion(trig); cadence(trig); ship_classes(trig);
    std::cout << "all-range mechanics core checks passed (arena integration pending)\n";
}
