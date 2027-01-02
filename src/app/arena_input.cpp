#include "starfox/app/arena_input.hpp"
#include <stdexcept>
#include "starfox/input/arena_aim.hpp"

namespace starfox::app {
namespace {
input::ButtonMask buttons(SDL_Gamepad* pad) {
    using namespace input;
    ButtonMask result{};
    const auto horizontal=SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTX);
    const auto vertical=SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTY);
    const auto aim_x=SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_RIGHTX);
    const auto aim_y=SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_RIGHTY);
    if(aim_x < -8000)result|=aim_left;if(aim_x > 8000)result|=aim_right;
    if(aim_y < -8000)result|=aim_up;if(aim_y > 8000)result|=aim_down;
    if(horizontal < -8000 || SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_DPAD_LEFT)) result|=left;
    if(horizontal > 8000 || SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) result|=right;
    if(vertical < -8000 || SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_DPAD_UP)) result|=up;
    if(vertical > 8000 || SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_DPAD_DOWN)) result|=down;
    if(SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_SOUTH)) result|=x;
    if(SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_WEST)) result|=y;
    if(SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_NORTH)) result|=a;
    if(SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) result|=right_shoulder;
    if(SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_START)) result|=start;
    if(SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)>8000
        || SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_EAST)) result|=b;
    return result;
}
}
void ArenaInput::reserve_touch_players(unsigned mask) {
    if(mask>3 || pads_[0] || pads_[1])throw std::invalid_argument("Reserve touch players before attaching controllers");
    touch_players_=mask;
}
bool ArenaInput::attach(SDL_JoystickID id) {
    if(!id || !SDL_IsGamepad(id)) return false;
    for(auto* pad:pads_) if(pad && SDL_GetGamepadID(pad)==id) return false;
    for(unsigned player=0;player<2;++player) if(!pads_[player] && !(touch_players_&(1U<<player))) {
        auto* pad=SDL_OpenGamepad(id);if(!pad) return false;
        pads_[player]=pad;
        // A held Start on connection isn't a new pause request.
        previous_[player]=buttons(pad);
        held_[player]=previous_[player];pending_fire_[player]=pending_transform_[player]=false;
        trigger_down_[player]=SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)>8000;
        return true;
    }
    return false;
}
void ArenaInput::detach(SDL_JoystickID id) {
    for(unsigned player=0;player<2;++player) if(device(player)==id && pads_[player]) {
        SDL_CloseGamepad(pads_[player]);pads_[player]=nullptr;previous_[player]=0;
        held_[player]=0;pending_fire_[player]=pending_transform_[player]=trigger_down_[player]=false;
    }
}
void ArenaInput::close() noexcept {
    for(auto& pad:pads_) {if(pad) SDL_CloseGamepad(pad);pad=nullptr;}
    previous_={};held_={};pending_fire_={};pending_transform_={};trigger_down_={};
}
SDL_JoystickID ArenaInput::device(unsigned player) const noexcept {
    return player<2 && pads_[player]?SDL_GetGamepadID(pads_[player]):0;
}
ArenaInputSample ArenaInput::sample(std::array<input::ButtonMask,2> keyboard) {
    ArenaInputSample result{keyboard,false};
    for(unsigned player=0;player<2;++player) {
        if(pads_[player] && !SDL_GamepadConnected(pads_[player])) detach(device(player));
        if(pads_[player]) {
            result.buttons[player]=buttons(pads_[player]);
            trigger_down_[player]=SDL_GetGamepadAxis(pads_[player],SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)>8000;
        }
        result.pause_pressed|=(result.buttons[player]&input::start) && !(previous_[player]&input::start);
        if((result.buttons[player]&input::b) && !(previous_[player]&input::b)) pending_fire_[player]=true;
        if((result.buttons[player]&input::a) && !(previous_[player]&input::a)) pending_transform_[player]=true;
        previous_[player]=result.buttons[player];
        held_[player]=result.buttons[player];
    }
    return result;
}
void ArenaInput::note_event(const SDL_Event& event) noexcept {
    if(event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        const auto player=event.key.scancode==SDL_SCANCODE_C?0:event.key.scancode==SDL_SCANCODE_SPACE?1:2;
        if(player<2 && !pads_[player]) pending_fire_[player]=true;
        const auto transforming=event.key.scancode==SDL_SCANCODE_V?0:event.key.scancode==SDL_SCANCODE_F?1:2;
        if(transforming<2 && !pads_[transforming]) pending_transform_[transforming]=true;
    } else if(event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button==SDL_GAMEPAD_BUTTON_EAST) {
        for(unsigned player=0;player<2;++player)
            if(pads_[player] && device(player)==event.gbutton.which) pending_fire_[player]=true;
    } else if(event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button==SDL_GAMEPAD_BUTTON_NORTH) {
        for(unsigned player=0;player<2;++player)
            if(pads_[player] && device(player)==event.gbutton.which) pending_transform_[player]=true;
    } else if(event.type==SDL_EVENT_GAMEPAD_AXIS_MOTION && event.gaxis.axis==SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
        for(unsigned player=0;player<2;++player) if(pads_[player] && device(player)==event.gaxis.which) {
            const bool down=event.gaxis.value>8000;
            if(down && !trigger_down_[player]) pending_fire_[player]=true;
            trigger_down_[player]=down;
        }
    }
}
std::array<input::ButtonMask,2> ArenaInput::consume_tick() noexcept {
    auto result=held_;
    for(unsigned player=0;player<2;++player) {
        if(pending_fire_[player]) result[player]|=input::b;
        if(pending_transform_[player]) result[player]|=input::a;
        pending_fire_[player]=pending_transform_[player]=false;
    }
    return result;
}
}
