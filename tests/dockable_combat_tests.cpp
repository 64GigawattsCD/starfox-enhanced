#include "starfox/simulation/arena_save.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
using namespace starfox::simulation;
#define check(ok) do {if(!(ok))throw std::runtime_error("mech combat check at line " + std::to_string(__LINE__));} while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}check(caught);}
DockPoint q(int x,int y,int z){return {x*256,y*256,z*256};}
TrigTables trig_fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i){auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));bytes[512+i*2]=bits;bytes[513+i*2]=bits>>8;}
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}
int main() {
    const auto trig=trig_fixture();
    DockSite a{{10,DockBodyKind::mech,24}},b{{20,DockBodyKind::mech,100}};
    a.position={-48,-104,-1400};a.half_extent={32,104,32};a.socket_offset={0,-152,0};a.egress_offset={0,-224,0};
    b=a;b.body={20,DockBodyKind::mech,100};b.position[0]=48;
    ArenaCombat game{{},{},std::nullopt,{},false,{a,b}};
    const auto controller=[&](const ArenaCombatState& state) {
        DockableMechs value{DockableWorld(state.mechs->sites,state.flight.interior,state.mechs->spawn),state.flight.terrain};
        value.load_state(state.mechs->controller);return value;
    };
    std::array<AllRangeControls,2> input{};input[0].transform=input[1].transform=true;
    game.tick(input,{},trig,false,{10,20});
    check(controller(game.state()).world().ownership().cores[0].body==10);
    check(controller(game.state()).world().ownership().cores[1].body==20);
    input[0].brake=input[1].brake=true;
    game.tick(input,{true,true},trig); // Held press cannot eject; muzzle is socket/core.
    check(game.state().shots_fired[0]==1 && game.state().shots_fired[1]==1);
    check(game.state().shots[0].position[1]==-256*256);
    // The authored Kestrel bay seats the core at the visible cradle, without
    // moving the free entry/egress points or rewriting a legacy layout.
    {
        auto ca=a,cb=b;ca.body.maximum_health=100;
        ca.socket_offset=cb.socket_offset={0,-112,0};ca.capture_half_extent=cb.capture_half_extent=48;
        ArenaCombat cradle{{},{},std::nullopt,{},false,{ca,cb}};
        std::array<AllRangeControls,2> controls{};controls[0].transform=controls[1].transform=true;
        cradle.tick(controls,{},trig,false,cradle.dock_targets());
        check(controller(cradle.state()).world().ownership().cores[0].body==10);
        check(controller(cradle.state()).world().ownership().cores[1].body==20);
        check(cradle.state().flight.pilots[0].position[1]==-216*256);
        controls={};controls[0].brake=controls[1].brake=true;
        for(unsigned n=0;n<150 && !cradle.state().clear_tick;++n)cradle.tick(controls,{true,true},trig);
        check(cradle.state().clear_tick && cradle.state().damage_dealt[0] && cradle.state().damage_dealt[1]);
        // Fly each ejected core around a return circuit with ordinary controls.
        // No pose writes, teleportation, fake endpoints or body healing.
        for(unsigned player=0;player<2;++player) {
            const auto body_id=player?20U:10U;const auto before=controller(cradle.state());
            const auto parked=before.world().body_positions()[player];const auto health=before.world().ownership().bodies[player].health;
            controls={};controls[0].brake=controls[1].brake=true;controls[player].transform=true;
            cradle.tick(controls,{},trig,false,cradle.dock_targets());
            check(!controller(cradle.state()).world().ownership().cores[player].body);
            check(cradle.state().flight.pilots[player].position[1]==-328*256);
            unsigned waypoint=0,steps=0;std::optional<ArenaCombat> continuation;
            for(;steps<600;++steps) {
                const auto& pilot=cradle.state().flight.pilots[player];
                DockPoint target{parked[0]+(player?400:-400)*256,-280*256,parked[2]-350*256};
                if(waypoint==1)target={parked[0],-280*256,parked[2]-350*256};
                if(waypoint==2)target={parked[0],-256*256,parked[2]};
                double dx=double(target[0])-pilot.position[0],dz=double(target[2])-pilot.position[2];
                if(waypoint<2 && std::hypot(dx,dz)<80*256){++waypoint;continue;}
                const auto desired_yaw=static_cast<std::uint16_t>(std::lround(std::atan2(dx,dz)*65536/(2*std::numbers::pi)));
                int turn=static_cast<std::uint16_t>(desired_yaw-pilot.yaw);if(turn>=32768)turn-=65536;
                const int desired_pitch=std::clamp(int(std::lround(std::atan2(double(target[1])-pilot.position[1],std::max(1.,std::hypot(dx,dz)))*65536/(2*std::numbers::pi))),-8192,8192);
                const auto& profile=handling(pilot.ship);
                const bool held=controls[player].transform;controls={};controls[0].brake=controls[1].brake=true;
                controls[player].yaw=std::abs(turn)>profile.yaw/2?(turn>0?1:-1):0;
                controls[player].pitch=std::abs(desired_pitch-pilot.pitch)>profile.pitch/2?(desired_pitch>pilot.pitch?1:-1):0;
                if(waypoint==2 && std::abs(dx)<48*256 && std::abs(dz)<48*256
                    && std::abs(pilot.position[1]+216*256)<48*256 && !held)controls[player].transform=true;
                if(steps==20){continuation.emplace();continuation->restore(std::get<ArenaCombatState>(decode_arena_save(encode_arena_save(cradle.state(),123),123,true)));}
                const auto targets=cradle.dock_targets();cradle.tick(controls,{},trig,false,targets);
                if(continuation){continuation->tick(controls,{},trig,false,targets);check(continuation->state()==cradle.state());}
                if(controller(cradle.state()).world().ownership().cores[player].body==body_id)break;
            }
            check(steps<600);
            const auto returned=controller(cradle.state());
            check(returned.world().body_positions()[player]==parked && returned.world().ownership().bodies[player].health==health);
            check(returned.world().ownership().cores[1-player].body==(player?10:20));
            std::cout<<"cradle flight redock player="<<player+1<<" ticks="<<steps+1<<'\n';
            controls={};controls[0].brake=controls[1].brake=true;cradle.tick(controls,{},trig);
        }
    }
    const auto bytes=encode_arena_save(game.state(),123);
    check(bytes[8]==10);
    ArenaCombat resumed;resumed.restore(std::get<ArenaCombatState>(decode_arena_save(bytes,123,true)));
    check(resumed.state()==game.state());
    const auto paused=game.state();game.tick(input,{true,true},trig,true);check(game.state()==paused);
    input={};input[0].brake=input[1].brake=true;
    for(unsigned n=0;n<110 && !game.state().clear_tick;++n) {
        game.tick(input,{true,true},trig);resumed.tick(input,{true,true},trig);
        check(game.state()==resumed.state());
    }
    check(game.state().clear_tick && game.state().damage_dealt[0] && game.state().damage_dealt[1]);
    check(game.state().health[0]==100 && game.state().health[1]==100);
    check(controller(game.state()).world().ownership().bodies[0].health<24); // Natural boss aim hits the occupied hull.
    // Hull shots damage only the chassis, with emergency ejection next tick.
    ArenaCombat damage{{},{},std::nullopt,{},false,{a,b}};
    input={};input[0].transform=input[1].transform=true;damage.tick(input,{},trig,false,{10,20});
    input={};input[0].brake=input[1].brake=true;
    for(unsigned n=0;n<2;++n) {
        auto state=damage.state();state.shots={};state.boss_delay=20;
        state.shots[0]={q(-48,-104,-1500),q(0,0,100),1,2};damage.restore(state);damage.tick(input,{},trig);
        check(damage.state().health[0]==100 && damage.state().damage_received[0]==0);
        check(controller(damage.state()).world().ownership().bodies[0].health==12*(1-n));
    }
    damage.tick(input,{},trig);check(!controller(damage.state()).world().ownership().cores[0].body);
    check(controller(damage.state()).world().ownership().cores[1].body==20);
    check(damage.state().flight.pilots[0].position[1]==-328*256);
    // Direct core hits retain the normal reserves/respawn lifecycle.
    for(unsigned n=0;n<9;++n) {
        auto state=damage.state();state.shots={};state.boss_delay=20;state.invulnerability[0]=0;
        auto from=state.flight.pilots[0].position;from[2]-=50*256;
        state.shots[0]={from,q(0,0,100),10,2};damage.restore(state);damage.tick(input,{},trig);
    }
    check(damage.state().health[0]==0 && damage.state().respawn[0]==60 && damage.state().reserves[0]==1);
    auto dead=damage.state();dead.respawn[0]=1;damage.restore(dead);damage.tick(input,{},trig);
    check(damage.state().health[0]==100 && !damage.state().respawn[0]);
    check(controller(damage.state()).world().ownership().bodies[0].health==0);
    check(encode_arena_save(std::get<ArenaCombatState>(decode_arena_save(encode_arena_save(damage.state(),123),123,true)),123)==encode_arena_save(damage.state(),123));
    // Reject malformed, mixed-clock and mixed-health snapshots atomically.
    for(std::size_t size=0;size<bytes.size();++size)rejects([&]{decode_arena_save(std::span(bytes).first(size),123,true);});
    const auto before=damage.state();auto invalid=before;++invalid.flight.ticks;
    rejects([&]{damage.restore(invalid);});check(damage.state()==before);
    invalid=before;--invalid.health[0];rejects([&]{damage.restore(invalid);});check(damage.state()==before);
    auto far=damage.state();far.shots={};far.shots[0]={q(0,-100,16384),q(0,0,-128),2,2};
    damage.restore(far);damage.tick(input,{},trig); // Valid legacy shot bounds remain safe in body-relative queries.
    // Ejection preserves a parked body; separate players continue independently.
    ArenaCombat drive{{},{},std::nullopt,{},false,{a,b}};
    input={};input[0].transform=input[1].transform=true;drive.tick(input,{},trig,false,{10,20});
    input={};input[0].pitch=-1;input[1].brake=true;
    for(unsigned n=0;n<8;++n)drive.tick(input,{},trig);
    const auto moved=controller(drive.state());check(moved.world().body_positions()[0][2]>-1400*256);
    check(moved.world().body_positions()[1]==q(48,-104,-1400));
    input[0].transform=true;drive.tick(input,{},trig);
    check(!controller(drive.state()).world().ownership().cores[0].body);
    const auto parked=controller(drive.state()).world().body_positions()[0];
    input[0].transform=false;drive.tick(input,{},trig);
    check(controller(drive.state()).world().body_positions()[0]==parked);
    std::cout << "mech combat: two-player boss clear, independent chassis/core damage, ejection, respawn and save continuation passed\n";
}
