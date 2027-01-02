#pragma once
#include "starfox/input/buttons.hpp"
#include "starfox/simulation/all_range.hpp"

namespace starfox::input {
inline simulation::AllRangeControls all_range_controls(ButtonMask buttons) noexcept {
    simulation::AllRangeControls result;
    result.yaw = static_cast<std::int8_t>(bool(buttons & right)-bool(buttons & left));
    result.pitch = static_cast<std::int8_t>(bool(buttons & down)-bool(buttons & up));
    result.boost = (buttons & x) != 0;
    result.brake = (buttons & y) != 0;
    result.transform = (buttons & a) != 0;
    result.lock = (buttons & right_shoulder) != 0;
    return result;
}
}
