#include "starfox/assets/runtime_bundle.hpp"
#include "starfox/simulation/game_simulation.hpp"
#include "starfox/input/buttons.hpp"
#include "starfox/input/arena_aim.hpp"
#include "starfox/input/coop_replay.hpp"
#include "starfox/campaign/pack.hpp"
#include "starfox/simulation/arena_room.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <cstdlib>
#include <tuple>
#include <cmath>
#include <numbers>
using namespace starfox;
namespace {
void check(bool value,const char* message) {if(!value) throw std::runtime_error(message);}
void tick(simulation::GameSimulation& game,input::ButtonMask p1=input::b|input::y,
          input::ButtonMask p2=input::b,input::ButtonMask pressed=0) {
    const std::array second{input::TickInput{p2,0,0}};game.set_secondary_inputs(second);
    const auto result=game.tick({p1,pressed,0});
    if(game.campaign_arena()) check(result.audio_port_writes.empty() && !result.prelude_instructions,
        "arena ran native prelude/audio commands");
}
}
int main(int argc,char** argv) try {
    const bool expect_failed_gates=argc==6 && std::string_view{argv[5]}=="--expect-failed-gates";
    const bool redock_mechs=argc==6 && (std::string_view{argv[5]}=="--redock-mechs" || std::string_view{argv[5]}=="--redock-ground");
    if(argc!=2 && argc!=5 && !expect_failed_gates && !redock_mechs) throw std::runtime_error("usage: starfox_campaign_arena_check ASSETS.BIN [PACK NATIVE_INPUTS NEW_RECORDING [--expect-failed-gates | --redock-mechs | --redock-ground]]");
    if(std::filesystem::file_size(argv[1])>64*1024*1024) throw std::runtime_error("asset companion too large");
    std::ifstream file(argv[1],std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};
    check(bytes.size()>=12,"missing asset companion");
    const auto manifest=std::uint32_t(bytes[8])|(std::uint32_t(bytes[9])<<8)|(std::uint32_t(bytes[10])<<16)|(std::uint32_t(bytes[11])<<24);
    auto bundle=assets::decode_runtime_bundle(bytes,manifest);
    std::optional<campaign::Pack> pack;
    if(argc>=5) {
        pack=campaign::load(argv[2]);check(pack->ex && pack->route && pack->route->has_arena(),"expected EX arena route pack");
        campaign::apply(*pack,bundle.starfox_ex_rom,manifest);
    }
    assets::RomImage rom{std::move(bundle.starfox_ex_rom)};
    if(pack) for(const auto& line:pack->dialogue) rom.mark_authored_dialogue(line.offset,line.id);
    const auto symbols=assets::SymbolMap::parse(bundle.starfox_ex_symbols);
    const auto make=[&] {
        auto game=std::make_unique<simulation::GameSimulation>(rom,symbols,pack?pack->start_symbol:"LEVEL1_1",std::span<const std::uint8_t>{},true);
        game->set_experience(simulation::Experience::starfox_ex);
        game->set_timing_mode(simulation::TimingMode::unlocked_20_fps);
        return game;
    };
    if(pack) {
        check(!std::filesystem::exists(argv[4]),"recording already exists");
        const auto native=input::load_coop_replay(argv[3],pack->start_symbol,manifest);
        auto game=make();game->configure_campaign_route(*pack->route);game->configure_local_players(2);
        std::ofstream recording(argv[4]);check(bool(recording),"cannot create recording");
        recording<<"SFE_COOP_INPUT_V1 "<<pack->start_symbol<<' '<<manifest<<'\n';
        std::array<input::InputLatch,2> latches;
        bool arena_seen=false,native_seen=false;unsigned last_mission=campaign::ending;
        std::unique_ptr<simulation::GameSimulation> gate_reference,mech_reference;
        bool mech_reference_started=false;unsigned mech_continuation_checks{};
        unsigned returning_player{},return_waypoint{},return_start{},return_health{};
        bool eject_requested{},departed{},transform_held{};simulation::DockPoint parked{};
        if(pack->route->has_flight_gates()) {
            gate_reference=make();gate_reference->configure_campaign_route(*pack->route);gate_reference->configure_local_players(2);
        }
        unsigned gate_continuation_checks{};
        std::vector<bool> gate_completed(pack->route->missions.size()),gate_saved(pack->route->missions.size()),gate_visited(pack->route->missions.size());
        if(pack->route->has_flight_gates()) {
            const auto gate_bytes=game->campaign_flight_gates()?game->campaign_flight_gates()->save_state():std::vector<std::uint8_t>{};
            game=game->restored_state(game->save_state());
            check((game->campaign_flight_gates()?game->campaign_flight_gates()->save_state():std::vector<std::uint8_t>{})==gate_bytes,
                "pending gate checkpoint changed during game restoration");
        }
        std::tuple<bool,bool,bool,std::uint32_t> previous_dialogue{};
        for(unsigned tick=0;tick<5000;++tick) {
            // Match the runtime's host phases. Native intermission/frontend
            // timers must advance between logic ticks on multi-stage routes.
            unsigned phases=0;
            do {game->present_frame();check(++phases<=120,"campaign phase gate did not advance");}
            while(!game->logic_tick_ready());
            if(game->campaign_mission()!=last_mission) {
                last_mission=game->campaign_mission();gate_visited[last_mission]=true;
                std::cout<<"mission-entry tick="<<tick<<" mission="<<last_mission<<" arena="<<bool(game->campaign_arena())<<'\n';
            }
            std::array<input::ButtonMask,2> masks;
            if(const auto* arena=game->campaign_arena()) {
                arena_seen=true;
                check(!arena->state().lost,"arena team lost");
                masks={input::b|input::y,input::b};
                const auto& authored=pack->route->missions[game->campaign_mission()].terrain;
                check(arena->state().flight.terrain.elevations==authored,"campaign did not load authored terrain");
                if(arena->state().mechs) {
                    const auto step=arena->state().flight.ticks;
                    for(auto& mask:masks)mask=input::b|input::y|(step==0?input::a:0);
                    if(std::any_of(arena->state().mechs->sites.begin(),arena->state().mechs->sites.end(),[](const auto& site){return site.body.kind==simulation::DockBodyKind::tank;})) {
                        if(step>=1 && step<=4)masks[1]=input::y|input::aim_up;
                        if(step>=10 && step<20)masks[1]|=input::right;
                    }
                    if(redock_mechs && returning_player<2) {
                        const auto& state=arena->state();const auto& definition=*state.mechs;
                        simulation::ArenaGroundController driven{simulation::DockableWorld(definition.sites,state.flight.interior,definition.spawn),state.flight.terrain};
                        driven.load_state(definition.controller);const auto& world=driven.world();
                        check(world.sites().size()==2 && world.sites()[0].body.id==10 && world.sites()[1].body.id==20,"redock probe requires the two authored training bays");
                        masks={input::y,input::y};
                        if(step==0)masks={input::y|input::a,input::y|input::a};
                        else if(step>1) {
                            const auto p=returning_player;const auto body_id=world.sites()[p].body.id;
                            check(state.health[p] && state.reserves[p]==2,"return flight lost a core/life");
                            check(world.ownership().bodies[p].health,"return flight lost its chassis");
                            if(!eject_requested) {
                                check(world.ownership().cores[p].body==body_id,"return flight did not start docked");
                                parked=world.body_positions()[p];return_health=world.ownership().bodies[p].health;
                                masks[p]|=input::a;eject_requested=true;return_start=step;
                            } else if(departed && world.ownership().cores[p].body==body_id) {
                                check(world.body_positions()[p]==parked && world.ownership().bodies[p].health<=return_health,"redocking moved or healed the parked chassis");
                                check(world.ownership().cores[1-p].body==world.sites()[1-p].body.id,"return flight changed partner occupancy");
                                std::cout<<"campaign-mech-redock player="<<p+1<<" arena-tick="<<step<<" flight-ticks="<<step-return_start
                                    <<" core-hp="<<state.health[p]<<" hull-hp="<<world.ownership().bodies[p].health<<'\n';
                                ++returning_player;return_waypoint=0;eject_requested=departed=transform_held=false;
                            } else {
                                check(!world.ownership().cores[p].body,"return flight failed to eject");departed=true;
                                check(step-return_start<600,"return flight exceeded tick budget");
                                const auto& pilot=state.flight.pilots[p];simulation::DockPoint target{};
                                const auto& site=world.sites()[p];
                                const int approach=parked[1]+(site.socket_offset[1]-std::min(40,std::max(0,site.capture_half_extent-8)))*256;
                                double dx{},dz{};
                                do {
                                    target={parked[0]+(p?400:-400)*256,approach-24*256,parked[2]-350*256};
                                    if(return_waypoint==1)target={parked[0],approach-24*256,parked[2]-350*256};
                                    if(return_waypoint==2)target={parked[0],approach,parked[2]};
                                    dx=double(target[0])-pilot.position[0];dz=double(target[2])-pilot.position[2];
                                    if(return_waypoint<2 && std::hypot(dx,dz)<80*256)++return_waypoint;else break;
                                } while(true);
                                const auto angle=static_cast<std::uint16_t>(std::lround(std::atan2(dx,dz)*65536/(2*std::numbers::pi)));
                                int turn=static_cast<std::uint16_t>(angle-pilot.yaw);if(turn>=32768)turn-=65536;
                                const int pitch=std::clamp(int(std::lround(std::atan2(double(target[1])-pilot.position[1],std::max(1.,std::hypot(dx,dz)))*65536/(2*std::numbers::pi))),-8192,8192);
                                const auto& profile=simulation::handling(pilot.ship);
                                if(std::abs(turn)>profile.yaw/2)masks[p]|=turn>0?input::right:input::left;
                                if(std::abs(pitch-pilot.pitch)>profile.pitch/2)masks[p]|=pitch>pilot.pitch?input::down:input::up;
                                const bool docking=return_waypoint==2 && std::abs(dx)<site.capture_half_extent*256 && std::abs(dz)<site.capture_half_extent*256
                                    && std::abs(pilot.position[1]-parked[1]-world.sites()[p].socket_offset[1]*256)<site.capture_half_extent*256 && !transform_held;
                                if(docking)masks[p]|=input::a;transform_held=docking;
                            }
                        }
                    }
                    if(redock_mechs && returning_player==2)for(unsigned p=0;p<2;++p) {
                        const auto& site=arena->state().mechs->sites[p];
                        if(site.body.kind==simulation::DockBodyKind::tank && arena->state().flight.pilots[p].pitch>-1536)masks[p]|=input::aim_up;
                    }
                    if(step==30) {
                        auto saved=game->restored_state(game->save_state());
                        check(saved->campaign_arena()->state()==arena->state(),"campaign checkpoint lost mech state");
                        auto altered=*pack->route;altered.missions[game->campaign_mission()].mechs[0].body.maximum_health+=1;
                        auto incompatible=make();incompatible->configure_campaign_route(altered);incompatible->configure_local_players(2);bool rejected=false;
                        try{static_cast<void>(incompatible->restored_state(game->save_state()));}catch(const std::runtime_error&){rejected=true;}
                        check(rejected,"campaign checkpoint accepted changed chassis layout");
                        if(pack->route->missions[game->campaign_mission()].ground_entry) {
                            auto changed=*pack->route;(*changed.missions[game->campaign_mission()].ground_entry)[0][0]+=256;
                            auto other=make();other->configure_campaign_route(changed);other->configure_local_players(2);bool wrong_entry=false;
                            try{static_cast<void>(other->restored_state(game->save_state()));}catch(const std::runtime_error&){wrong_entry=true;}
                            check(wrong_entry,"campaign checkpoint accepted changed core entry");
                        }
                        mech_reference=std::move(saved);mech_reference_started=true;
                        std::cout<<"mech-game-checkpoint tick="<<tick<<" layout-mismatch=rejected\n";
                    }
                } else if(arena->state().lock_on) {
                    const auto step=arena->state().flight.ticks;
                    for(auto& mask:masks)mask=input::right_shoulder|input::b|input::y|(step==0?input::a:0);
                    if(step==11) {
                        auto saved=game->restored_state(game->save_state());
                        check(saved->campaign_arena()->state()==arena->state(),"lock-on campaign checkpoint lost guided combat");
                    }
                } else if(!arena->state().flight.interior.solids.empty()) {
                    const auto step=arena->state().flight.ticks;
                    for(unsigned p=0;p<2;++p) {
                        const auto start=15+p*4,stop=145+p*4;masks[p]=step==0?input::a:0;
                        if(step>=start && step<stop+16)masks[p]|=input::up;
                        if(step>=stop)masks[p]|=input::y;
                        if(step>=stop+16)masks[p]|=input::b;
                    }
                } else if(!arena->state().flight.terrain.flat() || arena->state().boss_program) {
                    const auto step=arena->state().flight.ticks;
                    for(unsigned p=0;p<2;++p) {
                        masks[p]=step==0?input::a:0;
                        if(step>=15)masks[p]|=input::y;
                        if(step>=15 && step<23+p)masks[p]|=input::up;
                        if(step>=26)masks[p]|=input::b;
                    }
                    if(step==30) {
                        auto saved=game->restored_state(game->save_state());
                        check(saved->campaign_arena()->state()==arena->state(),"authored terrain checkpoint lost state");
                    }
                }
                if(arena->state().clear_tick) {
                    check(arena->state().damage_dealt[0] && arena->state().damage_dealt[1],"both pilots must damage arena boss");
                    std::cout<<"arena-clear tick="<<tick<<" damage="<<arena->state().damage_dealt[0]<<','<<arena->state().damage_dealt[1]<<'\n';
                    masks={input::start,0};
                }
            } else {native_seen=true;check(tick<native.size(),"native input recording exhausted");masks=native[tick];}
            recording<<tick<<' '<<masks[0]<<' '<<masks[1]<<'\n';
            for(unsigned p=0;p<2;++p) latches[p].sample(masks[p]);
            const std::array secondary{latches[1].consume()};game->set_secondary_inputs(secondary);
            const auto primary=latches[0].consume();
            static_cast<void>(game->tick(primary));
            if(mech_reference) {
                if(!mech_reference_started)for(unsigned n=0;n<phases;++n)mech_reference->present_frame();
                mech_reference_started=false;
                check(mech_reference->logic_tick_ready(),"mech checkpoint changed source timing");
                mech_reference->set_secondary_inputs(secondary);static_cast<void>(mech_reference->tick(primary));
                check(game->campaign_mission()==mech_reference->campaign_mission() && game->campaign_clears()==mech_reference->campaign_clears()
                    && game->campaign_complete()==mech_reference->campaign_complete(),"mech checkpoint changed progression");
                check(bool(game->campaign_arena())==bool(mech_reference->campaign_arena()) && (!game->campaign_arena()
                    || game->campaign_arena()->state()==mech_reference->campaign_arena()->state()),"mech checkpoint continuation diverged");
                ++mech_continuation_checks;
            }
            if(gate_reference) {
                for(unsigned n=0;n<phases;++n)gate_reference->present_frame();
                check(gate_reference->logic_tick_ready(),"gate checkpoint changed source timing");
                gate_reference->set_secondary_inputs(secondary);static_cast<void>(gate_reference->tick(primary));
                check(game->campaign_mission()==gate_reference->campaign_mission()
                    && game->campaign_clears()==gate_reference->campaign_clears(),"gate checkpoint changed route progression");
                check(game->objects().save_state()==gate_reference->objects().save_state(),"gate checkpoint changed native objects");
                const auto* a=game->campaign_flight_gates();const auto* b=gate_reference->campaign_flight_gates();
                check(bool(a)==bool(b) && (!a || a->save_state()==b->save_state()),"gate checkpoint continuation diverged");
                if(game->campaign_arena())check(gate_reference->campaign_arena()
                    && game->campaign_arena()->state()==gate_reference->campaign_arena()->state(),"gate checkpoint changed arena continuation");
                ++gate_continuation_checks;
            }
            if(const auto* gates=game->campaign_flight_gates()) {
                const auto index=game->campaign_mission();
                check(expect_failed_gates || !gates->gates().state().failed,"campaign flight gates failed");
                check(!expect_failed_gates || !gates->gates().complete(),"expected gate failure but sequence completed");
                if(gates->active() && !gate_saved[index] && (gates->gates().state().distance>=1000 || gates->gates().state().failed)) {
                    const auto gate_bytes=gates->save_state();
                    const auto snapshot=game->save_state();auto restored=game->restored_state(snapshot);
                    check(restored->campaign_flight_gates() && restored->campaign_flight_gates()->save_state()==gate_bytes,
                        "active gate checkpoint changed during game restoration");
                    auto changed=*pack->route;auto& changed_x=changed.missions[index].flight_gates->gates[0].x;
                    changed_x+=changed_x==32768?-1:1;
                    auto incompatible=make();incompatible->configure_campaign_route(changed);
                    bool rejected=false;try{static_cast<void>(incompatible->restored_state(snapshot));}
                    catch(const std::runtime_error&){rejected=true;}
                    check(rejected,"game checkpoint accepted changed gate geometry");
                    game=std::move(restored);gate_saved[index]=true;
                    std::cout<<"gate-game-checkpoint mission="<<index<<" tick="<<tick+1<<'\n';
                }
                const auto* current=game->campaign_flight_gates();
                if((expect_failed_gates?current->gates().state().failed:current->gates().complete()) && !gate_completed[index]) {
                    gate_completed[index]=true;std::cout<<(expect_failed_gates?"gate-failed mission=":"gate-complete mission=")<<index<<" tick="<<tick+1<<" owners=";
                    for(std::size_t n=0;n<current->gates().state().cleared;++n)std::cout<<unsigned(current->gates().state().cleared_by[n]);
                    std::cout<<'\n';
                }
            } else check(!pack->route->missions[game->campaign_mission()].flight_gates,"mission gate owner missing");
            if(std::getenv("STARFOX_TEST_DIALOGUE_EDGES")) {
                const auto line=game->dialogue_state();
                const auto current=std::tuple{line.active,line.text_visible,line.alternate_portraits,line.text_address};
                if(current!=previous_dialogue) {
                    std::cout<<"dialogue-edge tick="<<tick+1<<" active="<<line.active<<" visible="<<line.text_visible
                        <<" alternate="<<line.alternate_portraits<<" address="<<line.text_address
                        <<" id="<<rom.authored_dialogue_id(line.text_address)<<'\n';
                    previous_dialogue=current;
                }
            }
            if(game->campaign_complete()) {
                recording.flush();check(bool(recording),"recording write failed");
                check(arena_seen && native_seen,"mixed route did not visit both adapters");
                check(!redock_mechs || returning_player==2,"campaign completed before both real-flight redocks");
                for(std::size_t n=0;n<gate_completed.size();++n)
                    if(gate_visited[n] && pack->route->missions[n].flight_gates)
                        check(gate_completed[n] && gate_saved[n],"visited mission gates did not activate, restore and reach the expected outcome");
                if(pack->route->has_flight_gates())check(std::find(gate_completed.begin(),gate_completed.end(),true)!=gate_completed.end(),"no campaign gate outcomes observed");
                if(mech_reference)std::cout<<"mech-game-continuation checks="<<mech_continuation_checks<<'\n';
                if(gate_reference)std::cout<<"gate-game-continuation checks="<<gate_continuation_checks<<'\n';
                std::cout<<"mixed-route complete=1 ticks="<<tick+1<<" clears="<<game->campaign_clears()<<'\n';return 0;
            }
        }
        throw std::runtime_error("mixed campaign did not complete within tick budget");
    }
    campaign::Route route;route.identity=0x41524e01;
    route.missions={{"first","",{{"clear",1}},campaign::MissionKind::arena_sentry},
                    {"finale","",{{"clear",campaign::ending}},campaign::MissionKind::arena_sentry}};
    route.validate();
    {
        auto locked_route=route;locked_route.missions[0].lock_on=true;
        locked_route.missions[0].boss_program=simulation::shield_sentry_program();
        auto locked=make();locked->configure_campaign_route(locked_route);locked->configure_local_players(2);
        const auto held=input::right_shoulder|input::b|input::y;
        for(unsigned i=0;i<11;++i)tick(*locked,held|(i==0?input::a:0),held|(i==0?input::a:0));
        const auto snapshot=locked->save_state();auto copy=locked->restored_state(snapshot);
        check(copy->campaign_arena()->state()==locked->campaign_arena()->state(),"native checkpoint lost lock-on state");
        auto other=make();locked_route.missions[0].lock_on=false;other->configure_campaign_route(locked_route);
        bool rejected=false;try{static_cast<void>(other->restored_state(snapshot));}
        catch(const std::runtime_error& error){rejected=std::string(error.what()).find("targeting rules")!=std::string::npos;}
        check(rejected,"native checkpoint accepted changed targeting rules");
        for(unsigned i=0;i<400 && !locked->campaign_arena()->state().clear_tick;++i){tick(*locked,held,held);tick(*copy,held,held);}
        const auto& state=locked->campaign_arena()->state();
        check(state.clear_tick && state.damage_dealt[0] && state.damage_dealt[1] && state==copy->campaign_arena()->state(),"native guided co-op continuation failed");
        tick(*locked,0,0,input::start);
        check(locked->campaign_mission()==1 && !locked->campaign_arena()->state().lock_on,"mission transition leaked targeting rules");
    }
    {
        auto terrain_route=route;terrain_route.missions[0].terrain.fill(128);terrain_route.missions[1].terrain.fill(256);
        auto terrain_game=make();terrain_game->configure_campaign_route(terrain_route);
        for(unsigned i=0;i<30;++i)tick(*terrain_game);
        const auto snapshot=terrain_game->save_state();auto resumed_terrain=terrain_game->restored_state(snapshot);
        check(resumed_terrain->campaign_arena()->state()==terrain_game->campaign_arena()->state(),"terrain campaign save lost state");
        // Construct a valid standalone v4 encounter inside the test-owned game
        // to verify that the campaign boundary rejects unauthored geometry.
        auto* injected=const_cast<simulation::ArenaCombat*>(terrain_game->campaign_arena());
        const auto prior=injected->state();auto interior=prior;
        interior.flight.interior.solids.push_back({1,{3500,-1000,3500},{3600,0,3600}});
        injected->restore(interior);const auto unsupported=terrain_game->save_state();injected->restore(prior);
        bool interior_rejected=false;
        try {static_cast<void>(terrain_game->restored_state(unsupported));}
        catch(const std::runtime_error& error) {interior_rejected=std::string(error.what()).find("interior does not match")!=std::string::npos;}
        check(interior_rejected,"campaign accepted an unauthored interior checkpoint");
        auto programmed=prior;programmed.boss_program=simulation::pulse_sentry_program();
        programmed.boss_health=360;programmed.boss_delay=0;programmed.damage_dealt={};programmed.boss_runtime={};
        injected->restore(programmed);const auto unowned_program=terrain_game->save_state();injected->restore(prior);
        bool program_rejected=false;
        try {static_cast<void>(terrain_game->restored_state(unowned_program));}
        catch(const std::runtime_error& error) {program_rejected=std::string(error.what()).find("boss program does not match")!=std::string::npos;}
        check(program_rejected,"campaign accepted an unauthored boss program checkpoint");
        auto mismatch=make();terrain_route.missions[0].terrain.fill(64);mismatch->configure_campaign_route(terrain_route);
        bool rejected=false;try {static_cast<void>(mismatch->restored_state(snapshot));}catch(const std::runtime_error&){rejected=true;}
        check(rejected,"campaign save accepted different terrain with the same route identity");
        for(unsigned i=0;i<100 && !terrain_game->campaign_arena()->state().clear_tick;++i) {
            tick(*terrain_game);tick(*resumed_terrain);
        }
        check(terrain_game->campaign_arena()->state().clear_tick && terrain_game->campaign_arena()->state()==resumed_terrain->campaign_arena()->state(),
            "terrain campaign combat continuation diverged");
        tick(*terrain_game,0,0,input::start);
        check(terrain_game->campaign_mission()==1 && terrain_game->campaign_arena()->state().flight.terrain.elevations[0]==256
            && terrain_game->campaign_arena()->state().flight.ticks==0,"arena transition retained previous terrain");
    }
    {
        auto room_route=route;room_route.missions[0].interior=simulation::training_interior();
        auto room_game=make();room_game->configure_campaign_route(room_route);
        std::unique_ptr<simulation::GameSimulation> continued;
        for(unsigned step=0;step<240;++step) {
            std::array<input::ButtonMask,2> masks{};
            for(unsigned p=0;p<2;++p) {
                const auto start=15+p*4,stop=145+p*4;
                if(!step)masks[p]|=input::a;
                if(step>=start && step<stop+16)masks[p]|=input::up;
                if(step>=stop)masks[p]|=input::y;
                if(step>=stop+16)masks[p]|=input::b;
            }
            tick(*room_game,masks[0],masks[1]);
            if(step==100) {
                const auto saved=room_game->save_state();continued=room_game->restored_state(saved);
                auto mismatch=make();auto wrong=room_route;wrong.missions[0].interior.solids[0].minimum[0]-=1;
                mismatch->configure_campaign_route(wrong);bool rejected=false;
                try {static_cast<void>(mismatch->restored_state(saved));}
                catch(const std::runtime_error& error){rejected=std::string(error.what()).find("interior does not match")!=std::string::npos;}
                check(rejected,"campaign save accepted changed interior with same route identity");
                std::reverse(room_route.missions[0].interior.solids.begin(),room_route.missions[0].interior.solids.end());
                auto reordered=make();reordered->configure_campaign_route(room_route);
                check(reordered->restored_state(saved)->campaign_arena()->state()==room_game->campaign_arena()->state(),
                    "equivalent reordered mission geometry rejected checkpoint");
            } else if(step>100)tick(*continued,masks[0],masks[1]);
        }
        const auto& result=room_game->campaign_arena()->state();
        check(result.clear_tick && result.damage_dealt[0] && result.damage_dealt[1]
            && result==continued->campaign_arena()->state(),"authored interior campaign continuation or two-player clear failed");
        tick(*room_game,0,0,input::start);
        check(room_game->campaign_mission()==1 && room_game->campaign_arena()->state().flight.interior.solids.empty(),
            "campaign handoff retained previous room geometry");
    }
    for(unsigned variant=0;variant<3;++variant) {
        const bool patrol=variant==1,shield=variant==2;
        auto program_route=route;program_route.missions[0].boss_program=shield?simulation::shield_sentry_program():patrol?simulation::patrol_sentry_program():simulation::pulse_sentry_program();
        auto programmed=make();programmed->configure_campaign_route(program_route);
        std::unique_ptr<simulation::GameSimulation> continued;
        for(unsigned step=0;step<240;++step) {
            std::array<input::ButtonMask,2> masks{};
            for(unsigned p=0;p<2;++p) {
                if(!step)masks[p]|=input::a;
                if(step>=15)masks[p]|=input::y;
                if(step>=15 && step<23+p)masks[p]|=input::up;
                if(step>=26)masks[p]|=input::b;
            }
            tick(*programmed,masks[0],masks[1]);
            if(continued)tick(*continued,masks[0],masks[1]);
            const auto& state=programmed->campaign_arena()->state();
            if(continued)check(state==continued->campaign_arena()->state(),"campaign boss resume diverged");
            if(step==7 || step==19 || step==143) {
                const auto saved=programmed->save_state();continued=programmed->restored_state(saved);
                check(state==continued->campaign_arena()->state(),"campaign boss checkpoint lost windup/recovery state");
                for(unsigned change=0;change<5;++change) {
                    auto wrong=program_route;
                    if(change==0)wrong.missions[0].boss_program.reset();
                    else if(change==1)wrong.missions[0].boss_program->phases[0].id=99;
                    else if(change==2)wrong.missions[0].boss_program->phases[1].health=239;
                    else if(change==3)wrong.missions[0].boss_program->patrol=simulation::ArenaBossPatrol{48,120};
                    else if(shield)wrong.missions[0].boss_program->weak_points[0].id=100;
                    else wrong.missions[0].boss_program->weak_points=simulation::shield_sentry_program().weak_points;
                    auto mismatch=make();mismatch->configure_campaign_route(wrong);bool rejected=false;
                    try {static_cast<void>(mismatch->restored_state(saved));}
                    catch(const std::runtime_error& error){rejected=std::string(error.what()).find("boss program does not match")!=std::string::npos;}
                    check(rejected,"campaign accepted changed boss definition with same route identity");
                }
            }
        }
        const auto& result=programmed->campaign_arena()->state();
        check(result.clear_tick==(patrol?192:180) && result.damage_dealt[0]==(shield?220:patrol?170:180) && result.damage_dealt[1]==(shield?220:patrol?190:180),
            "campaign programmed sentry did not retain the proven two-player clear");
        tick(*programmed,0,0,input::start);
        check(programmed->campaign_mission()==1 && !programmed->campaign_arena()->state().boss_program
            && programmed->campaign_arena()->state().flight.ticks==0,"campaign handoff retained previous boss program");
    }
    auto cadence=make();cadence->configure_campaign_route(route);
    cadence->set_timing_mode(simulation::TimingMode::original_speed);
    const auto cadence_native=cadence->map().save_state();
    check(!cadence->logic_tick_ready(),"new arena inherited a ready native phase gate");
    unsigned source_ticks=0;
    for(unsigned phase=0;phase<120;++phase) {
        cadence->present_frame();
        if(cadence->logic_tick_ready()) {tick(*cadence);++source_ticks;}
    }
    check(source_ticks==40 && cadence->campaign_arena()->state().flight.ticks==40
        && cadence->map().save_state()==cadence_native,"host phase clock failed to drive fixed-rate arena without native updates");
    auto game=make();game->configure_campaign_route(route);
    check(game->campaign_arena() && game->local_players()==2,"arena did not acquire two-pilot ownership");
    const auto native_before=game->map().save_state();
    for(unsigned step=0;step<30;++step) {tick(*game);for(unsigned frame=0;frame<12;++frame) game->present_frame();}
    check(game->map().save_state()==native_before,"arena advanced native map/video state");
    auto resumed=game->restored_state(game->save_state());
    check(resumed->campaign_arena() && resumed->campaign_arena()->state()==game->campaign_arena()->state(),"campaign checkpoint lost arena state");
    const auto before_pause=game->campaign_arena()->state();
    tick(*game,0,0,input::start);tick(*game,0,0);game->present_frame();
    check(game->paused() && game->campaign_arena()->state()==before_pause,"campaign pause advanced arena");
    tick(*game,0,0,input::start); // Unpause advances one neutral simulation tick.
    tick(*resumed,0,0);
    for(unsigned step=0;step<100 && !game->campaign_arena()->state().clear_tick;++step) {tick(*game);tick(*resumed);}
    check(game->campaign_arena()->state().clear_tick && game->campaign_arena()->state()==resumed->campaign_arena()->state(),
        "saved campaign combat continuation diverged");
    tick(*game,0,0,input::start);
    check(game->campaign_mission()==1 && game->campaign_clears()==1 && game->campaign_arena()
        && game->campaign_arena()->state().flight.ticks==0 && game->campaign_arena()->state().boss_health==240,
        "arena transition did not initialize fresh encounter");
    auto second=game->restored_state(game->save_state());
    check(second->campaign_mission()==1 && second->campaign_clears()==1 && second->campaign_arena(),"second mission checkpoint lost progress");
    for(unsigned step=0;step<100 && !game->campaign_arena()->state().clear_tick;++step) tick(*game);
    tick(*game,0,0,input::start);
    check(game->campaign_complete() && game->campaign_clears()==2 && game->campaign_score()==480,"arena route did not finish exactly once");
    const auto finished=game->campaign_arena()->state();tick(*game);
    check(game->campaign_arena()->state()==finished && game->campaign_clears()==2,"finished route advanced again");
    auto completed=game->restored_state(game->save_state());
    check(completed->campaign_complete() && completed->campaign_arena()->state()==finished,"completed checkpoint lost outcome");
    // Return ownership to a real native map and execute its strategies.
    route.identity=0x41524e02;route.missions[1]={"rail","LEVEL1_1",{{"clear",campaign::ending}}};
    auto mixed=make();mixed->configure_campaign_route(route);
    for(unsigned step=0;step<100 && !mixed->campaign_arena()->state().clear_tick;++step) tick(*mixed);
    tick(*mixed,0,0,input::start);
    check(!mixed->campaign_arena() && mixed->campaign_mission()==1 && mixed->campaign_clears()==1,"arena did not release native mission");
    const auto native_start=mixed->map().save_state();
    for(unsigned step=0;step<10;++step) tick(*mixed);
    check(mixed->map().save_state()!=native_start,"native mission stayed frozen after arena handoff");
    auto rail_saved=mixed->restored_state(mixed->save_state());
    check(!rail_saved->campaign_arena() && rail_saved->campaign_mission()==1,"native checkpoint acquired stale arena");
    bool rejected=false;try {mixed->configure_local_players(1);} catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"arena route accepted unsupported single-player setup");
    rail_saved->map().write_native_byte(symbols.find("NUMPLAYERS").front(),1);
    rejected=false;try {static_cast<void>(mixed->restored_state(rail_saved->save_state()));} catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"campaign checkpoint accepted incompatible player count");
    std::cout<<"campaign arena checks passed: native freeze, pause, saves, two clears, completion and native handoff\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
