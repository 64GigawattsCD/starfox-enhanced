#pragma once
#include "starfox/input/buttons.hpp"
#include <array>
#include <cmath>
namespace starfox::input {
// Arena-only extension in unused low SNES mask bits; native actions ignore them.
inline constexpr ButtonMask aim_left=1,aim_right=2,aim_up=4,aim_down=8;
inline std::array<std::int8_t,2> arena_aim(ButtonMask mask) noexcept {
    return {static_cast<std::int8_t>(bool(mask&aim_right)-bool(mask&aim_left)),
        static_cast<std::int8_t>(bool(mask&aim_down)-bool(mask&aim_up))};
}
// Positions use the caller's local coordinates; dead zone scales with its UI.
inline ButtonMask drag_aim(float dx,float dy,float dead_zone) noexcept {
    if(!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dead_zone) || dead_zone<=0)return 0;
    return (dx < -dead_zone?aim_left:dx > dead_zone?aim_right:0)
        | (dy < -dead_zone?aim_up:dy > dead_zone?aim_down:0);
}
}
