#include "starfox/app/arena_input.hpp"

namespace starfox::app {
namespace {
input::ButtonMask buttons(SDL_Gamepad* pad) {
    using namespace input;
    ButtonMask result{};
    const auto horizontal=SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTX);
    const auto vertical=SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTY);
    if(horizontal < -8000 || SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_DPAD_LEFT)) result|=left;
    if(horizontal > 8000 || SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) result|=right;
    if(vertical < -8000 || SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_DPAD_UP)) result|=up;
    if(vertical > 8000 || SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_DPAD_DOWN)) result|=down;
    if(SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_SOUTH)) result|=x;
    if(SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_WEST)) result|=y;
    if(SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_START)) result|=start;
    if(SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)>8000
        || SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_EAST)) result|=b;
    return result;
}
}
bool ArenaInput::attach(SDL_JoystickID id) {
    if(!id || !SDL_IsGamepad(id)) return false;
    for(auto* pad:pads_) if(pad && SDL_GetGamepadID(pad)==id) return false;
    for(unsigned player=0;player<2;++player) if(!pads_[player]) {
        auto* pad=SDL_OpenGamepad(id);if(!pad) return false;
        pads_[player]=pad;
        // A held Start on connection isn't a new pause request.
        previous_[player]=buttons(pad);
        return true;
    }
    return false;
}
void ArenaInput::detach(SDL_JoystickID id) {
    for(unsigned player=0;player<2;++player) if(device(player)==id && pads_[player]) {
        SDL_CloseGamepad(pads_[player]);pads_[player]=nullptr;previous_[player]=0;
    }
}
void ArenaInput::close() noexcept {
    for(auto& pad:pads_) {if(pad) SDL_CloseGamepad(pad);pad=nullptr;}
    previous_={};
}
SDL_JoystickID ArenaInput::device(unsigned player) const noexcept {
    return player<2 && pads_[player]?SDL_GetGamepadID(pads_[player]):0;
}
ArenaInputSample ArenaInput::sample(std::array<input::ButtonMask,2> keyboard) {
    ArenaInputSample result{keyboard,false};
    for(unsigned player=0;player<2;++player) {
        if(pads_[player] && !SDL_GamepadConnected(pads_[player])) detach(device(player));
        if(pads_[player]) result.buttons[player]=buttons(pads_[player]);
        result.pause_pressed|=(result.buttons[player]&input::start) && !(previous_[player]&input::start);
        previous_[player]=result.buttons[player];
    }
    return result;
}
}
