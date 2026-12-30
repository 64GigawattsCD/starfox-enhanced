#include "starfox/assets/runtime_bundle.hpp"
#include "starfox/simulation/game_simulation.hpp"
#include "starfox/input/buttons.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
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
    if(argc!=2) throw std::runtime_error("usage: starfox_campaign_arena_check ASSETS.BIN");
    if(std::filesystem::file_size(argv[1])>64*1024*1024) throw std::runtime_error("asset companion too large");
    std::ifstream file(argv[1],std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};
    check(bytes.size()>=12,"missing asset companion");
    const auto manifest=std::uint32_t(bytes[8])|(std::uint32_t(bytes[9])<<8)|(std::uint32_t(bytes[10])<<16)|(std::uint32_t(bytes[11])<<24);
    auto bundle=assets::decode_runtime_bundle(bytes,manifest);
    const assets::RomImage rom{std::move(bundle.starfox_ex_rom)};
    const auto symbols=assets::SymbolMap::parse(bundle.starfox_ex_symbols);
    const auto make=[&] {
        auto game=std::make_unique<simulation::GameSimulation>(rom,symbols,"LEVEL1_1",std::span<const std::uint8_t>{},true);
        game->set_experience(simulation::Experience::starfox_ex);
        return game;
    };
    campaign::Route route;route.identity=0x41524e01;
    route.missions={{"first","",{{"clear",1}},campaign::MissionKind::arena_sentry},
                    {"finale","",{{"clear",campaign::ending}},campaign::MissionKind::arena_sentry}};
    route.validate();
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
