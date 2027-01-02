#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace starfox::simulation {
enum class ArenaShip : std::uint8_t { balanced, interceptor, sentinel };
struct ArenaHandling {
    int minimum,cruise,maximum,acceleration,yaw,pitch,boost_cost;
    int walk,sprint,walker_yaw;
    std::string_view name;
};
inline constexpr std::array<ArenaHandling,3> arena_handling{{
    {12,24,40,2,512,256,2,8,16,1024,"BALANCED"},
    {16,30,48,3,640,320,3,6,12,768,"INTERCEPTOR"},
    {8,20,32,2,384,192,2,10,20,1280,"SENTINEL"}
}};
inline const ArenaHandling& handling(ArenaShip ship) {
    const auto index=static_cast<unsigned>(ship);
    if(index>=arena_handling.size())throw std::invalid_argument("unknown arena ship class");
    return arena_handling[index];
}
using ArenaShips=std::array<ArenaShip,2>;
}
