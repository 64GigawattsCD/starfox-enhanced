#include "starfox/assets/runtime_bundle.hpp"
#include "starfox/campaign/interception_pack.hpp"
#include "starfox/simulation/interception_save.hpp"
#include <fstream>
#include <iostream>
using namespace starfox;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
}
// Generate lifecycle fixtures through real simulation inputs, using the user's
// existing asset companion. No window/audio or injected runtime state.
int main(int argc,char** argv) try {
    check(argc==4,"usage: starfox_interception_checkpoint_check ASSETS SCENARIO NEW_OUTPUT");
    check(std::filesystem::file_size(argv[1])<=64*1024*1024,"asset companion too large");
    std::ifstream input(argv[1],std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(input),{}};
    check(bytes.size()>=12,"missing asset companion");
    const auto manifest=std::uint32_t(bytes[8])|(std::uint32_t(bytes[9])<<8)|(std::uint32_t(bytes[10])<<16)|(std::uint32_t(bytes[11])<<24);
    auto bundle=assets::decode_runtime_bundle(bytes,manifest);
    const auto pack=campaign::load_interception_pack(argv[2]);
    campaign::apply(pack.encounters,bundle.starfox_ex_rom,manifest);
    const assets::RomImage rom{std::move(bundle.starfox_ex_rom)};
    const auto trig=simulation::TrigTables::load(rom,assets::SymbolMap::parse(bundle.starfox_ex_symbols));
    check(pack.strategy.threats.size()==1 && pack.strategy.lock_on,"expected one-threat lock-on lifecycle fixture");
    const std::filesystem::path output{argv[3]};check(!std::filesystem::exists(output),"choose fresh output folder");
    std::filesystem::create_directories(output);
    std::ofstream receipt(output/"fixtures.json");receipt<<"[";bool first=true;
    const auto save=[&](std::string_view name,simulation::InterceptionSession& game,bool terminal) {
        const auto snapshot=game.snapshot();
        const auto write=[&](const auto& path){const auto data=simulation::encode_interception_save(game.snapshot(),manifest);std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),data.size());check(bool(f),"cannot write checkpoint");};
        write(output/(std::string(name)+".sfe"));
        for(unsigned i=0;i<20;++i)game.tick({}, {},trig);
        if(terminal)check(game.snapshot()==snapshot,"terminal checkpoint advanced");
        write(output/(std::string(name)+"-expected.sfe"));
        if(!first)receipt<<',';first=false;
        receipt<<"{\"name\":\""<<name<<"\",\"start_tick\":"<<snapshot.strategy.ticks<<",\"end_tick\":"<<game.strategy().ticks
               <<",\"limit\":"<<snapshot.strategy.ticks+20<<",\"retreat\":"<<snapshot.strategy.retreat_ticks<<",\"won\":"<<snapshot.strategy.won<<",\"lost\":"<<snapshot.strategy.lost<<"}";
    };
    const auto make=[&](){return simulation::InterceptionSession(pack.strategy,pack.missions);};
    auto travel=make();if(pack.strategy.crew){travel.switch_wingman(0);travel.switch_wingman(1);}
    travel.tick({}, {},trig);check(travel.select(pack.strategy.threats[0].id),"cannot select lifecycle threat");
    travel.tick({}, {},trig);check(!travel.arena() && travel.strategy().selected,"fixture lacks travel interval");
    save("travel",travel,false);
    auto retreat=make();retreat.tick({}, {},trig);retreat.select(pack.strategy.threats[0].id);
    bool defeated=false;
    for(unsigned i=0;i<10000 && !defeated;++i) {
        std::array<simulation::AllRangeControls,2> controls{};
        if(retreat.arena())for(unsigned p=0;p<2;++p){controls[p].brake=true;controls[p].transform=retreat.arena()->state().flight.pilots[p].vehicle==simulation::ArenaVehicle::flight;}
        const auto event=retreat.tick(controls,{},trig);
        if(event){check(event->outcome==simulation::InterceptionOutcome::defeated,"unexpected no-fire outcome");defeated=true;}
    }
    check(defeated && retreat.strategy().retreat_ticks==30 && !retreat.arena(),"natural team defeat did not produce retreat");
    save("retreat",retreat,false);
    auto victory=make();victory.tick({}, {},trig);victory.select(pack.strategy.threats[0].id);
    for(unsigned i=0;i<4000 && !victory.strategy().won && !victory.strategy().lost;++i) {
        std::array<simulation::AllRangeControls,2> controls{};
        if(victory.arena())for(auto& control:controls){control.lock=true;control.brake=true;control.transform=victory.arena()->state().flight.ticks==0;}
        const auto event=victory.tick(controls,{true,true},trig);
        if(event)check(event->outcome==simulation::InterceptionOutcome::cleared && event->damage[0] && event->damage[1],"victory lacked both players");
    }
    check(victory.strategy().won,"victory fixture failed");save("victory",victory,true);
    auto loss=make();for(unsigned i=0;i<10000 && !loss.strategy().lost;++i)loss.tick({}, {},trig);
    check(loss.strategy().lost,"unopposed threat did not destroy home");save("home-loss",loss,true);
    receipt<<"]\n";check(bool(receipt),"cannot write fixture receipt");
    std::cout<<"Lifecycle checkpoints generated: travel, natural team defeat/retreat, two-player victory, home loss\n";return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
