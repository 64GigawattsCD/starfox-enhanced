#pragma once
#include "starfox/input/buttons.hpp"
#include <array>
namespace starfox::input {
// Arena-only extension in unused low SNES mask bits; native actions ignore them.
inline constexpr ButtonMask aim_left=1,aim_right=2,aim_up=4,aim_down=8;
inline std::array<std::int8_t,2> arena_aim(ButtonMask mask) noexcept {
    return {static_cast<std::int8_t>(bool(mask&aim_right)-bool(mask&aim_left)),
        static_cast<std::int8_t>(bool(mask&aim_down)-bool(mask&aim_up))};
}
}
