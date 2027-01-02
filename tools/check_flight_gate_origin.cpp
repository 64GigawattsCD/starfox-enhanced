#include "starfox/simulation/flight_gates.hpp"
#include "starfox/simulation/map_vm.hpp"
#include <iostream>
#include <memory>
using namespace starfox::simulation;
void require(bool value){if(!value)throw std::runtime_error("Authored gate origin check failed");}
int main() try {
    // Synthetic map instructions only: native wait-distance 1000, then end.
    // No ROM companion, audio, renderer or physical device is used.
    std::vector<std::uint8_t> bytes(0x10000);
    bytes[0x8200]=18;bytes[0x8201]=0xe8;bytes[0x8202]=3;bytes[0x8203]=2;
    starfox::assets::RomImage rom{std::move(bytes)};
    ObjectPool pool,restored_pool;
    const auto player=pool.allocate_after();require(restored_pool.allocate_after()==player);
    auto map=std::make_unique<MapVm>(rom,MapDatabase{rom,0x018000,0x018100},pool);
    auto resumed_map=std::make_unique<MapVm>(rom,MapDatabase{rom,0x018000,0x018100},restored_pool);
    const auto make=[] {
        std::vector<FlightGate> gates;for(unsigned n=1;n<=7;++n)gates.push_back({100*n,0,0,10,10});
        return AuthoredFlightGates{0x018203,1000,std::move(gates),100};
    };
    auto gates=make(),resumed=make();
    const std::array<GatePilot,2> pilots{{{0,0,true,1,0},{0,0,true,2,20}}};
    map->start(0x018200,player);
    gates.observe(map->cursor(),map->countdown(),65500,pilots);require(!gates.active());
    map->advance_distance(1);
    require(map->cursor()==0x018203 && map->countdown()==1000);
    gates.observe(map->cursor(),map->countdown(),65500,pilots);require(gates.active());
    unsigned comparisons{};
    for(unsigned step=1;step<=28;++step) {
        map->advance_distance(25);
        const auto z=static_cast<std::uint16_t>(65500+step*25);
        gates.observe(map->cursor(),map->countdown(),z,pilots);
        if(step==7) {
            resumed_map->load_state(map->save_state());
            resumed.load_state(gates.save_state());
            require(resumed.save_state()==gates.save_state());
        } else if(step>7) {
            resumed_map->advance_distance(25);
            resumed.observe(resumed_map->cursor(),resumed_map->countdown(),z,pilots);
            require(resumed.save_state()==gates.save_state());
            require(resumed_map->save_state()==map->save_state());++comparisons;
        }
    }
    require(gates.gates().complete() && resumed.gates().complete() && comparisons==21);
    std::cout<<"Synthetic native wait origin: cursor=018203, seven gates, 21 map/gate checkpoint continuation comparisons passed\n";
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
