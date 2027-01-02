#pragma once
#include "starfox/input/buttons.hpp"
#include <array>

namespace starfox::input {
// Keep a map swap press from becoming a transform when contact starts combat.
class WingmanControls {
public:
    std::array<bool,2> sample(const std::array<ButtonMask,2>& buttons,bool on_map) {
        std::array<bool,2> requests{};
        for(unsigned p=0;p<2;++p) {
            const bool held=(buttons[p]&a)!=0;
            if(!held)blocked_[p]=false;
            if(on_map && held && !held_[p]){requests[p]=true;blocked_[p]=true;}
            held_[p]=held;
        }
        return requests;
    }
    bool allow_transform(unsigned player) const {return player<2 && !blocked_[player];}
private:
    std::array<bool,2> held_{},blocked_{};
};
}
