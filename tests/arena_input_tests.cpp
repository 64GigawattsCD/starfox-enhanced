#include "starfox/app/arena_input.hpp"
#include "starfox/input/all_range_controls.hpp"
#include "starfox/simulation/arena_combat.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace starfox;
namespace {
void check(bool value,const char* message) {
    if(!value) throw std::runtime_error(std::string(message)+": "+SDL_GetError());
}
struct SdlLifetime {~SdlLifetime(){SDL_Quit();}};
struct VirtualPad {
    SDL_JoystickID id{};SDL_Joystick* raw{};
    VirtualPad() {
        SDL_VirtualJoystickDesc desc{};SDL_INIT_INTERFACE(&desc);
        desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;desc.vendor_id=0x1209;desc.product_id=0x5354;
        desc.naxes=SDL_GAMEPAD_AXIS_COUNT;desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
        desc.axis_mask=(1U<<SDL_GAMEPAD_AXIS_COUNT)-1;
        desc.button_mask=(1U<<SDL_GAMEPAD_BUTTON_COUNT)-1;
        desc.name="Arena virtual controller fixture";
        id=SDL_AttachVirtualJoystick(&desc);check(id!=0,"attach virtual pad");
        raw=SDL_OpenJoystick(id);check(raw!=nullptr,"open virtual joystick");
        reset();
    }
    VirtualPad(const VirtualPad&)=delete;
    ~VirtualPad(){detach();}
    void axis(SDL_GamepadAxis axis,int value) {check(SDL_SetJoystickVirtualAxis(raw,axis,static_cast<Sint16>(value)),"set axis");}
    void button(SDL_GamepadButton button,bool value) {check(SDL_SetJoystickVirtualButton(raw,button,value),"set button");}
    void reset() {
        for(int a=0;a<SDL_GAMEPAD_AXIS_COUNT;++a) axis(static_cast<SDL_GamepadAxis>(a),a>=SDL_GAMEPAD_AXIS_LEFT_TRIGGER?-32768:0);
        for(int b=0;b<SDL_GAMEPAD_BUTTON_COUNT;++b) button(static_cast<SDL_GamepadButton>(b),false);
        SDL_UpdateGamepads();
    }
    void detach() {
        if(raw) SDL_CloseJoystick(raw);raw=nullptr;
        if(id) SDL_DetachVirtualJoystick(id);id=0;
        SDL_UpdateGamepads();
    }
};
simulation::TrigTables trig_fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i) {
        const auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));
        bytes[512+i*2]=static_cast<std::uint8_t>(bits);bytes[513+i*2]=static_cast<std::uint8_t>(bits>>8);
    }
    return simulation::TrigTables::load(assets::RomImage{std::move(bytes)},
        assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}
}
int main() try {
    // Virtual devices only: no window, audio or physical-controller discovery.
    for(const auto* name:{"HIDAPI","XINPUT","RAWINPUT","WGI","DINPUT","GAMEINPUT"}) {
        const auto hint="SDL_JOYSTICK_"+std::string(name);
        SDL_SetHintWithPriority(hint.c_str(),"0",SDL_HINT_OVERRIDE);
    }
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    SdlLifetime lifetime;check(SDL_Init(SDL_INIT_GAMEPAD),"initialize SDL gamepads");
    VirtualPad first,second,waiting;
    app::ArenaInput input;
    check(input.attach(first.id) && input.attach(second.id),"assign two pads");
    check(!input.attach(first.id) && !input.attach(waiting.id),"duplicate/full slot assignment accepted");
    check(input.device(0)==first.id && input.device(1)==second.id,"slot identity mismatch");
    check(input.sample({input::b,input::up}).buttons==std::array<input::ButtonMask,2>{0,0},"connected pad did not override keyboard");
    first.axis(SDL_GAMEPAD_AXIS_LEFTX,-20000);first.axis(SDL_GAMEPAD_AXIS_LEFTY,-20000);
    first.button(SDL_GAMEPAD_BUTTON_SOUTH,true);
    second.axis(SDL_GAMEPAD_AXIS_LEFTX,20000);second.axis(SDL_GAMEPAD_AXIS_LEFTY,20000);
    second.button(SDL_GAMEPAD_BUTTON_WEST,true);second.button(SDL_GAMEPAD_BUTTON_EAST,true);
    SDL_UpdateGamepads();auto sampled=input.sample({});
    check(sampled.buttons[0]==(input::left|input::up|input::x),"P1 axes/boost routing wrong");
    check(sampled.buttons[1]==(input::right|input::down|input::y|input::b),"P2 axes/brake/fire routing wrong");
    first.reset();second.reset();
    first.axis(SDL_GAMEPAD_AXIS_LEFTX,8000);first.axis(SDL_GAMEPAD_AXIS_LEFTY,-8000);
    first.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767);SDL_UpdateGamepads();
    check(input.sample({}).buttons[0]==input::b,"dead zone or trigger fire mapping wrong");
    first.reset();
    first.button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT,true);SDL_UpdateGamepads();
    check(input.sample({}).buttons[0]==input::right,"D-pad mapping wrong");
    first.reset();
    first.button(SDL_GAMEPAD_BUTTON_START,true);second.button(SDL_GAMEPAD_BUTTON_START,true);SDL_UpdateGamepads();
    check(input.sample({}).pause_pressed,"simultaneous Start did not produce a pause edge");
    check(!input.sample({}).pause_pressed,"held Start repeated");
    const auto removed=first.id;first.detach();
    // Exercise the disconnected-pointer fallback before the remove event.
    sampled=input.sample({input::left|input::b,0});
    check(sampled.buttons[0]==(input::left|input::b) && !sampled.pause_pressed,
        "disconnect latched input or retriggered partner's held Start");
    check(input.device(0)==0 && input.device(1)==second.id,"disconnect reassigned surviving pilot");
    input.detach(removed); // delayed SDL removal is harmless
    waiting.button(SDL_GAMEPAD_BUTTON_START,true);SDL_UpdateGamepads();
    check(input.attach(waiting.id) && input.device(0)==waiting.id,"replacement did not fill free slot");
    check(!input.sample({}).pause_pressed,"held Start on connection toggled pause");
    waiting.reset();second.reset();static_cast<void>(input.sample({}));
    second.button(SDL_GAMEPAD_BUTTON_START,true);SDL_UpdateGamepads();
    check(input.sample({}).pause_pressed,"surviving pilot lost future pause edges");
    waiting.reset();second.reset();static_cast<void>(input.sample({}));
    simulation::ArenaCombat game;const auto trig=trig_fixture();
    waiting.button(SDL_GAMEPAD_BUTTON_WEST,true); // P1 brakes while P2 cruises
    waiting.button(SDL_GAMEPAD_BUTTON_EAST,true);second.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767);
    for(unsigned tick=0;tick<120;++tick) {
        waiting.axis(SDL_GAMEPAD_AXIS_LEFTX,tick<3?20000:0);
        second.axis(SDL_GAMEPAD_AXIS_LEFTX,tick<3?-20000:0);
        // Return to the original heading after the initial independent turn.
        if(tick>=3 && tick<6) {waiting.axis(SDL_GAMEPAD_AXIS_LEFTX,-20000);second.axis(SDL_GAMEPAD_AXIS_LEFTX,20000);}
        SDL_UpdateGamepads();sampled=input.sample({});
        game.tick({input::all_range_controls(sampled.buttons[0]),input::all_range_controls(sampled.buttons[1])},
            {bool(sampled.buttons[0]&input::b),bool(sampled.buttons[1]&input::b)},trig);
    }
    check(game.state().clear_tick && game.state().damage_dealt[0] && game.state().damage_dealt[1],
        "sampled controllers did not clear the boss with both pilots contributing");
    check(game.state().health[0] && game.state().health[1],"controller clear lost a pilot");
    std::cout<<"arena controller checks passed; clear_tick="<<game.state().clear_tick
        <<" damage="<<game.state().damage_dealt[0]<<','<<game.state().damage_dealt[1]
        <<" hotplug=passed pause=passed\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
