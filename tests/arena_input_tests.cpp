#include "starfox/app/arena_input.hpp"
#include "starfox/app/arena_touch_ui.hpp"
#include "starfox/input/all_range_controls.hpp"
#include "starfox/input/arena_aim.hpp"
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
void pump(app::ArenaInput& input) {
    SDL_Event event;
    while(SDL_PollEvent(&event)) input.note_event(event);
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
    first.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,true);SDL_UpdateGamepads();
    auto lock_sample=input.sample({});
    check(input::all_range_controls(lock_sample.buttons[0]).lock && !input::all_range_controls(lock_sample.buttons[1]).lock,"lock hold crossed controller owners");
    first.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,false);second.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,true);SDL_UpdateGamepads();
    lock_sample=input.sample({});
    check(!input::all_range_controls(lock_sample.buttons[0]).lock && input::all_range_controls(lock_sample.buttons[1]).lock,"lock release changed partner hold");
    second.reset();
    first.reset();second.reset();
    first.axis(SDL_GAMEPAD_AXIS_RIGHTX,16000);first.axis(SDL_GAMEPAD_AXIS_RIGHTY,-16000);
    second.axis(SDL_GAMEPAD_AXIS_RIGHTX,-16000);second.axis(SDL_GAMEPAD_AXIS_RIGHTY,16000);SDL_UpdateGamepads();
    const auto aiming=input.sample({});
    check(input::arena_aim(aiming.buttons[0])==std::array<std::int8_t,2>{1,-1} && input::arena_aim(aiming.buttons[1])==std::array<std::int8_t,2>{-1,1},"independent right-stick aim missing");
    check(!input::all_range_controls(aiming.buttons[0]).yaw && !input::all_range_controls(aiming.buttons[0]).pitch,"turret aim steered hull");
    first.axis(SDL_GAMEPAD_AXIS_RIGHTX,8000);first.axis(SDL_GAMEPAD_AXIS_RIGHTY,-8000);SDL_UpdateGamepads();
    check(input::arena_aim(input.sample({}).buttons[0])==std::array<std::int8_t,2>{0,0},"turret dead zone incorrect");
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
    input.discard_pending_actions();SDL_FlushEvents(SDL_EVENT_FIRST,SDL_EVENT_LAST);
    waiting.button(SDL_GAMEPAD_BUTTON_NORTH,true);SDL_UpdateGamepads();
    waiting.button(SDL_GAMEPAD_BUTTON_NORTH,false);SDL_UpdateGamepads();pump(input);static_cast<void>(input.sample({}));
    check(input.consume_tick()[0]==input::a && input.consume_tick()[0]==0,"short transform tap lost or repeated");
    // A complete native SDL button tap before one host poll must survive.
    waiting.button(SDL_GAMEPAD_BUTTON_EAST,true);SDL_UpdateGamepads();
    waiting.button(SDL_GAMEPAD_BUTTON_EAST,false);SDL_UpdateGamepads();pump(input);
    check(input.sample({}).buttons[0]==0,"released button remained held");
    for(unsigned frame=0;frame<8;++frame) static_cast<void>(input.sample({}));
    auto tick_buttons=input.consume_tick();
    check(tick_buttons[0]==input::b && tick_buttons[1]==0,"short SDL fire tap lost or crossed players");
    simulation::ArenaCombat tapped;const auto tap_trig=trig_fixture();
    tapped.tick({input::all_range_controls(tick_buttons[0]),input::all_range_controls(tick_buttons[1])},
        {bool(tick_buttons[0]&input::b),bool(tick_buttons[1]&input::b)},tap_trig);
    for(unsigned tick=0;tick<8;++tick) {
        tick_buttons=input.consume_tick();
        tapped.tick({input::all_range_controls(tick_buttons[0]),input::all_range_controls(tick_buttons[1])},
            {bool(tick_buttons[0]&input::b),bool(tick_buttons[1]&input::b)},tap_trig);
    }
    check(tapped.state().shots_fired[0]==1 && tapped.state().shots_fired[1]==0,"catch-up repeated a single fire tap");
    // Trigger transitions use the same event/tick path.
    second.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767);SDL_UpdateGamepads();
    second.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,-32768);SDL_UpdateGamepads();pump(input);
    static_cast<void>(input.sample({}));tick_buttons=input.consume_tick();
    check(tick_buttons[0]==0 && tick_buttons[1]==input::b,"short trigger pull lost");
    waiting.button(SDL_GAMEPAD_BUTTON_EAST,true);SDL_UpdateGamepads();pump(input);
    static_cast<void>(input.sample({}));
    check((input.consume_tick()[0]&input::b) && (input.consume_tick()[0]&input::b),"held fire stopped after first tick");
    waiting.button(SDL_GAMEPAD_BUTTON_EAST,false);SDL_UpdateGamepads();pump(input);static_cast<void>(input.sample({}));
    waiting.button(SDL_GAMEPAD_BUTTON_EAST,true);SDL_UpdateGamepads();
    waiting.button(SDL_GAMEPAD_BUTTON_EAST,false);SDL_UpdateGamepads();pump(input);static_cast<void>(input.sample({}));
    input.discard_pending_actions();
    check(input.consume_tick()[0]==0,"paused fire leaked into resumed gameplay");
    simulation::ArenaCombat game;const auto trig=trig_fixture();
    waiting.button(SDL_GAMEPAD_BUTTON_WEST,true); // P1 brakes while P2 cruises
    waiting.button(SDL_GAMEPAD_BUTTON_EAST,true);second.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767);
    for(unsigned tick=0;tick<120;++tick) {
        waiting.axis(SDL_GAMEPAD_AXIS_LEFTX,tick<3?20000:0);
        second.axis(SDL_GAMEPAD_AXIS_LEFTX,tick<3?-20000:0);
        // Return to the original heading after the initial independent turn.
        if(tick>=3 && tick<6) {waiting.axis(SDL_GAMEPAD_AXIS_LEFTX,-20000);second.axis(SDL_GAMEPAD_AXIS_LEFTX,20000);}
        SDL_UpdateGamepads();pump(input);static_cast<void>(input.sample({}));tick_buttons=input.consume_tick();
        game.tick({input::all_range_controls(tick_buttons[0]),input::all_range_controls(tick_buttons[1])},
            {bool(tick_buttons[0]&input::b),bool(tick_buttons[1]&input::b)},trig);
    }
    check(game.state().clear_tick && game.state().damage_dealt[0] && game.state().damage_dealt[1],
        "sampled controllers did not clear the boss with both pilots contributing");
    check(game.state().health[0] && game.state().health[1],"controller clear lost a pilot");
    waiting.reset();second.reset();pump(input);static_cast<void>(input.sample({}));input.discard_pending_actions();
    waiting.button(SDL_GAMEPAD_BUTTON_EAST,true);second.button(SDL_GAMEPAD_BUTTON_EAST,true);SDL_UpdateGamepads();
    waiting.button(SDL_GAMEPAD_BUTTON_EAST,false);second.button(SDL_GAMEPAD_BUTTON_EAST,false);SDL_UpdateGamepads();
    pump(input);static_cast<void>(input.sample({}));waiting.detach();static_cast<void>(input.sample({}));
    tick_buttons=input.consume_tick();
    check(tick_buttons[0]==0 && tick_buttons[1]==input::b,"disconnect kept stale fire or cleared partner tap");
    SDL_Event key{};key.type=SDL_EVENT_KEY_DOWN;key.key.scancode=SDL_SCANCODE_C;
    input.note_event(key);key.type=SDL_EVENT_KEY_UP;input.note_event(key);static_cast<void>(input.sample({}));
    check(input.consume_tick()[0]==input::b && input.consume_tick()[0]==0,"keyboard fire tap did not consume once");
    key.type=SDL_EVENT_KEY_DOWN;key.key.scancode=SDL_SCANCODE_SPACE;input.note_event(key);
    static_cast<void>(input.sample({}));check(input.consume_tick()[1]==0,"keyboard overrode connected P2 pad");
    input.close();second.reset();app::ArenaInput hybrid;hybrid.reserve_touch_players(1);
    check(hybrid.attach(second.id) && !hybrid.device(0) && hybrid.device(1)==second.id,"controller stole touch-owned P1");
    input::ArenaTouch touch{1};
    // Lifecycle actions must be fresh presses, including taps between host polls.
    touch.down(1,90,410,200);touch.up(1,90);
    check(hybrid.sample(app::merge_arena_touch(touch,{})).pause_pressed,"short touch Start lost");
    check(!hybrid.sample(app::merge_arena_touch(touch,{})).pause_pressed,"released Start repeated");
    touch.down(1,91,410,200);
    check(hybrid.sample(app::merge_arena_touch(touch,{})).pause_pressed,"fresh Start did not rearm");
    for(unsigned i=0;i<8;++i)check(!hybrid.sample(app::merge_arena_touch(touch,{})).pause_pressed,"held Start repeated lifecycle action");
    touch.up(1,91);static_cast<void>(hybrid.sample(app::merge_arena_touch(touch,{})));
    const auto finger=[&](SDL_EventType type,SDL_FingerID id,float x,float y) {
        SDL_Event event{};event.type=type;event.tfinger.touchID=1;event.tfinger.fingerID=id;event.tfinger.x=x;event.tfinger.y=y;
        app::arena_touch_event(touch,event);
    };
    finger(SDL_EVENT_FINGER_DOWN,1,.41F,.82F);finger(SDL_EVENT_FINGER_UP,1,.41F,.82F);
    static_cast<void>(hybrid.sample(app::merge_arena_touch(touch,{})));
    for(unsigned i=0;i<8;++i)static_cast<void>(hybrid.sample(app::merge_arena_touch(touch,{})));
    check(hybrid.consume_tick()==std::array<input::ButtonMask,2>{input::b,0},"touch tap did not survive until simulation tick");
    check(hybrid.consume_tick()==std::array<input::ButtonMask,2>{},"touch tap repeated");
    finger(SDL_EVENT_FINGER_DOWN,1,.41F,.82F);finger(SDL_EVENT_FINGER_DOWN,2,.41F,.60F);
    finger(SDL_EVENT_FINGER_DOWN,3,.275F,.60F);finger(SDL_EVENT_FINGER_DOWN,4,.275F,.20F);
    second.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,true);second.button(SDL_GAMEPAD_BUTTON_WEST,true);
    second.button(SDL_GAMEPAD_BUTTON_EAST,true);second.button(SDL_GAMEPAD_BUTTON_NORTH,true);SDL_UpdateGamepads();
    simulation::ArenaCombat guided{{},{},simulation::shield_sentry_program(),{},true};
    for(unsigned tick=0;tick<400;++tick) {
        static_cast<void>(hybrid.sample(app::merge_arena_touch(touch,{})));const auto held=hybrid.consume_tick();
        guided.tick({input::all_range_controls(held[0]),input::all_range_controls(held[1])},
            {bool(held[0]&input::b),bool(held[1]&input::b)},trig);
        if(tick==0){finger(SDL_EVENT_FINGER_UP,4,.275F,.20F);second.button(SDL_GAMEPAD_BUTTON_NORTH,false);SDL_UpdateGamepads();}
    }
    check(guided.state().clear_tick && guided.state().damage_dealt[0] && guided.state().damage_dealt[1],"hybrid touch/controller lock-on did not clear shield boss");
    second.button(SDL_GAMEPAD_BUTTON_EAST,false);SDL_UpdateGamepads();hybrid.detach(second.id);
    static_cast<void>(hybrid.sample(app::merge_arena_touch(touch,{})));
    check(hybrid.consume_tick()[0]&(input::b|input::right_shoulder),"P2 disconnect cleared touch P1");
    SDL_Event focus{};focus.type=SDL_EVENT_WINDOW_FOCUS_LOST;app::arena_touch_event(touch,focus);
    hybrid.discard_pending_actions();static_cast<void>(hybrid.sample(app::merge_arena_touch(touch,{})));
    check(hybrid.consume_tick()==std::array<input::ButtonMask,2>{},"focus loss retained touch controls");
    {
        check(SDL_InitSubSystem(SDL_INIT_VIDEO),"initialize hidden coordinate test");
        struct Hidden {SDL_Window* window{};SDL_Renderer* renderer{};~Hidden(){SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);}} hidden;
        hidden.window=SDL_CreateWindow("Touch coordinate check",1280,720,SDL_WINDOW_HIDDEN);
        check(hidden.window!=nullptr,"create hidden coordinate window");hidden.renderer=SDL_CreateRenderer(hidden.window,"software");
        check(hidden.renderer!=nullptr,"create hidden coordinate renderer");
        check(SDL_SetRenderLogicalPresentation(hidden.renderer,448,304,SDL_LOGICAL_PRESENTATION_LETTERBOX),"set letterbox");
        float wx{},wy{};check(SDL_RenderCoordinatesToWindow(hidden.renderer,.41F*448,192+.82F*112,&wx,&wy),"map control to window");
        SDL_Event event{};event.type=SDL_EVENT_FINGER_DOWN;event.tfinger.touchID=2;event.tfinger.fingerID=99;
        event.tfinger.x=wx/1280;event.tfinger.y=wy/720;
        app::arena_touch_event(touch,event,hidden.renderer,448,304,192);
        check(touch.sample()[0]==input::b,"letterbox moved touch fire target");touch.reset();
        check(SDL_RenderCoordinatesToWindow(hidden.renderer,.41F*448,80,&wx,&wy),"map gameplay to window");
        event.tfinger.x=wx/1280;event.tfinger.y=wy/720;app::arena_touch_event(touch,event,hidden.renderer,448,304,192);
        check(touch.sample()[0]==0,"gameplay tap activated footer");
        event.tfinger.x=0;event.tfinger.y=.8F;app::arena_touch_event(touch,event,hidden.renderer,448,304,192);
        check(touch.sample()[0]==0,"letterbox bar activated footer");
    }
    std::cout<<"hybrid touch lock-on clear_tick="<<guided.state().clear_tick<<" damage="<<guided.state().damage_dealt[0]<<','<<guided.state().damage_dealt[1]<<'\n';
    std::cout<<"arena controller checks passed; clear_tick="<<game.state().clear_tick
        <<" damage="<<game.state().damage_dealt[0]<<','<<game.state().damage_dealt[1]
        <<" hotplug=passed pause=passed\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
