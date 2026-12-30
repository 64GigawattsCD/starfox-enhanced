#include "starfox/app/all_range_desktop.hpp"
#include "starfox/assets/runtime_bundle.hpp"
#include "starfox/assets/shape_decoder.hpp"
#include "starfox/input/all_range_controls.hpp"
#include "starfox/input/coop_replay.hpp"
#include "starfox/render/all_range_view.hpp"
#include "starfox/render/palette.hpp"
#include "starfox/render/scaled_text_renderer.hpp"
#include "starfox/timing/fixed_step.hpp"
#include <SDL3/SDL.h>

#include <charconv>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string_view>

namespace starfox::app {
namespace {
struct Options {
    std::filesystem::path assets, replay, record, capture;
    unsigned ticks{}, fps{60}, pause_at{}, pause_frames{};
    bool hidden{}, stalls{};
};
unsigned number(std::string_view value,unsigned minimum,unsigned maximum) {
    unsigned result{};
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result);
    if (parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size()
        || result<minimum || result>maximum) throw std::invalid_argument("arena numeric option out of range");
    return result;
}
Options parse(int argc,char** argv) {
    if (argc<2) throw std::invalid_argument(
        "usage: starfox_pc --arena ASSETS.BIN [--hidden --ticks N] [--replay FILE | --record FILE] "
        "[--fps 20..480] [--capture FILE.bmp] [--stalls] [--pause-at-frame N --pause-frames N]");
    Options options;options.assets=argv[1];
    for (int index=2;index<argc;++index) {
        const std::string_view option=argv[index];
        if (option=="--hidden") options.hidden=true;
        else if (option=="--stalls") options.stalls=true;
        else {
            if (++index>=argc) throw std::invalid_argument("missing arena option value");
            const std::string_view value=argv[index];
            if (option=="--ticks") options.ticks=number(value,1,100000);
            else if (option=="--fps") options.fps=number(value,20,480);
            else if (option=="--pause-at-frame") options.pause_at=number(value,1,1000000);
            else if (option=="--pause-frames") options.pause_frames=number(value,1,1000);
            else if (option=="--replay") options.replay=value;
            else if (option=="--record") options.record=value;
            else if (option=="--capture") options.capture=value;
            else throw std::invalid_argument("unknown arena option: "+std::string(option));
        }
    }
    if (!options.replay.empty() && !options.record.empty())
        throw std::invalid_argument("arena replay and recording are mutually exclusive");
    if (bool(options.pause_at)!=bool(options.pause_frames))
        throw std::invalid_argument("arena scheduled pause needs both options");
    if (options.hidden && !options.ticks && options.replay.empty())
        throw std::invalid_argument("hidden arena runs must be finite");
    if ((options.stalls || options.pause_at) && !options.ticks && options.replay.empty())
        throw std::invalid_argument("arena timing faults require a finite test");
    return options;
}
struct Surface {
    SDL_Window* window{};SDL_Renderer* renderer{};SDL_Texture* texture{};
    std::array<SDL_Gamepad*,2> pads{};
    ~Surface() {
        for (auto* pad:pads) if(pad) SDL_CloseGamepad(pad);
        SDL_DestroyTexture(texture);SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);
        SDL_Quit();
    }
    void add(SDL_JoystickID id) {
        for (auto* pad:pads) if (pad && SDL_GetGamepadID(pad)==id) return;
        for (auto& pad:pads) if(!pad) {pad=SDL_OpenGamepad(id);return;}
    }
    void remove(SDL_JoystickID id) {
        for (auto& pad:pads) if(pad && SDL_GetGamepadID(pad)==id) {SDL_CloseGamepad(pad);pad=nullptr;}
    }
};
input::ButtonMask pad_buttons(SDL_Gamepad* pad) {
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
    return result;
}
std::array<input::ButtonMask,2> keyboard_buttons() {
    using namespace input;
    const auto* keys=SDL_GetKeyboardState(nullptr);
    std::array<ButtonMask,2> result{};
    const std::array<std::array<SDL_Scancode,6>,2> mapping{{
        {SDL_SCANCODE_LEFT,SDL_SCANCODE_RIGHT,SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_Z,SDL_SCANCODE_X},
        {SDL_SCANCODE_A,SDL_SCANCODE_D,SDL_SCANCODE_W,SDL_SCANCODE_S,SDL_SCANCODE_LSHIFT,SDL_SCANCODE_LCTRL}}};
    constexpr std::array<ButtonMask,6> masks{left,right,up,down,x,y};
    for(unsigned p=0;p<2;++p) for(unsigned key=0;key<6;++key)
        if(keys[mapping[p][key]]) result[p]|=masks[key];
    return result;
}
assets::Shape arena_grid() {
    assets::Shape grid;
    grid.colour_words={0xc003};
    for(int line=-8;line<=8;++line) {
        const auto first=static_cast<std::uint8_t>(grid.vertices.size());
        const int offset=line*512;
        grid.vertices.insert(grid.vertices.end(),{{-4096,0,offset},{4096,0,offset},{offset,0,-4096},{offset,0,4096}});
        grid.faces.push_back({-1,0,{0,127,0},{first,static_cast<std::uint8_t>(first+1)}});
        grid.faces.push_back({-1,0,{0,127,0},{static_cast<std::uint8_t>(first+2),static_cast<std::uint8_t>(first+3)}});
    }
    grid.word_coordinates.resize(grid.vertices.size(),true);
    return grid;
}
std::uint64_t state_hash(const simulation::AllRangeState& state) {
    std::uint64_t hash=14695981039346656037ULL;
    const auto word=[&](std::uint64_t value) {for(unsigned b=0;b<8;++b) {hash^=(value>>(b*8))&255;hash*=1099511628211ULL;}};
    word(state.ticks);
    for(const auto& pilot:state.pilots) {
        for(auto coordinate:pilot.position) word(static_cast<std::uint32_t>(coordinate));
        word(pilot.yaw);word(static_cast<std::uint16_t>(pilot.pitch));word(static_cast<std::uint16_t>(pilot.bank));
        word(pilot.speed);word(pilot.boost_energy);word(pilot.active);
    }
    return hash;
}
}

int run_all_range_desktop(int argc,char** argv) try {
    auto options=parse(argc,argv);
    if(std::filesystem::file_size(options.assets)>64*1024*1024)
        throw std::invalid_argument("arena asset companion too large");
    std::ifstream file(options.assets,std::ios::binary);
    if(!file) throw std::runtime_error("cannot open arena asset companion");
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};
    if(bytes.size()<12) throw std::invalid_argument("truncated arena asset companion");
    const auto manifest=std::uint32_t(bytes[8])|(std::uint32_t(bytes[9])<<8)
        |(std::uint32_t(bytes[10])<<16)|(std::uint32_t(bytes[11])<<24);
    auto bundle=assets::decode_runtime_bundle(bytes,manifest);
    const assets::RomImage rom{std::move(bundle.starfox_ex_rom)};
    const auto symbols=assets::SymbolMap::parse(bundle.starfox_ex_symbols);
    const auto trig=simulation::TrigTables::load(rom,symbols);
    const auto ship=assets::ShapeDecoder{rom,symbols}.decode_by_name(symbols,"P1SHPARWING");
    const render::ScaledTextRenderer text{rom,symbols};
    const auto grid=arena_grid();
    input::CoopReplay replay;
    if(!options.replay.empty()) {
        replay=input::load_coop_replay(options.replay,"ALL_RANGE_V1",manifest);
        if(!options.ticks) options.ticks=static_cast<unsigned>(replay.size());
        if(options.ticks>replay.size()) throw std::invalid_argument("arena replay too short");
    }
    std::ofstream recording;
    if(!options.record.empty()) {
        if(std::filesystem::exists(options.record)) throw std::invalid_argument("arena recording already exists");
        recording.open(options.record);
        if(!recording) throw std::runtime_error("cannot create arena recording");
        recording<<"SFE_COOP_INPUT_V1 ALL_RANGE_V1 "<<manifest<<'\n';
    }
    if(!options.capture.empty() && std::filesystem::exists(options.capture))
        throw std::invalid_argument("arena capture already exists");
    Surface surface;
    const auto check=[](bool value){if(!value) throw std::runtime_error(SDL_GetError());};
    // No audio initialization: this experimental arena has no authored audio.
    check(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMEPAD));
    surface.window=SDL_CreateWindow("Star Fox Enhanced - All-range prototype",1120,480,
        SDL_WINDOW_RESIZABLE|(options.hidden?SDL_WINDOW_HIDDEN:0));check(surface.window!=nullptr);
    surface.renderer=SDL_CreateRenderer(surface.window,"software");check(surface.renderer!=nullptr);
    check(SDL_SetRenderLogicalPresentation(surface.renderer,448,192,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    surface.texture=SDL_CreateTexture(surface.renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,448,192);
    check(surface.texture!=nullptr);check(SDL_SetTextureScaleMode(surface.texture,SDL_SCALEMODE_NEAREST));
    int count{};auto* ids=SDL_GetGamepads(&count);
    for(int i=0;i<count;++i) surface.add(ids[i]);SDL_free(ids);
    simulation::AllRangeFlight flight;
    auto initial=flight.state();initial.pilots[1].yaw=32768;flight.restore(initial);
    timing::FixedStepClock clock;
    render::Framebuffer split(448,192);
    std::vector<std::uint8_t> rgba;
    std::array<input::ButtonMask,2> last_buttons{};
    bool running=true,paused=false;
    unsigned frame{},paused_frames{};
    auto previous=SDL_GetTicksNS();
    while(running) {
        const auto started=SDL_GetTicksNS();
        SDL_Event event;
        while(SDL_PollEvent(&event)) {
            if(event.type==SDL_EVENT_QUIT) running=false;
            else if(event.type==SDL_EVENT_GAMEPAD_ADDED) surface.add(event.gdevice.which);
            else if(event.type==SDL_EVENT_GAMEPAD_REMOVED) {
                surface.remove(event.gdevice.which);last_buttons={};
            } else if(event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if(event.key.scancode==SDL_SCANCODE_ESCAPE) running=false;
                if(event.key.scancode==SDL_SCANCODE_P) paused=!paused;
            } else if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST && !options.hidden) paused=true;
        }
        if(!running) break;
        auto buttons=keyboard_buttons();
        for(unsigned p=0;p<2;++p) if(surface.pads[p]) buttons[p]=pad_buttons(surface.pads[p]);
        bool start_pressed=false;
        if(replay.empty()) for(unsigned p=0;p<2;++p)
            start_pressed|=(buttons[p]&input::start) && !(last_buttons[p]&input::start);
        if(start_pressed) paused=!paused;
        last_buttons=buttons;
        ++frame;
        const bool scheduled_pause=options.pause_at && frame>=options.pause_at
            && frame-options.pause_at<options.pause_frames;
        auto elapsed=std::chrono::nanoseconds{started-previous};previous=started;
        if(options.ticks) {
            const auto now=std::uint64_t{frame}*1000000000/options.fps;
            const auto before=std::uint64_t{frame-1}*1000000000/options.fps;
            elapsed=std::chrono::nanoseconds{now-before};
            if(options.stalls && frame%73==0) elapsed=std::chrono::milliseconds{200};
        }
        const auto before_pause=flight.state();
        if(paused || scheduled_pause) {
            ++paused_frames;clock.reset();
        } else {
            const auto batch=clock.advance(elapsed);
            for(unsigned step=0;step<batch.simulation_steps;++step) {
                if((options.ticks && flight.state().ticks>=options.ticks)
                    || (recording.is_open() && flight.state().ticks>=100000)) break;
                const auto tick=flight.state().ticks;
                const auto held=replay.empty()?buttons:replay.at(static_cast<std::size_t>(tick));
                if(recording.is_open()) recording<<tick<<' '<<held[0]<<' '<<held[1]<<'\n';
                flight.tick({input::all_range_controls(held[0]),input::all_range_controls(held[1])},trig);
            }
        }
        if((paused || scheduled_pause) && flight.state()!=before_pause)
            throw std::runtime_error("arena pause changed simulation state");
        const std::array actors{
            render::all_range_pilot_instance(ship,1,flight.state().pilots[0]),
            render::all_range_pilot_instance(ship,2,flight.state().pilots[1]),
            render::AllRangeInstance{&grid,3,{0,0,0}}};
        for(unsigned p=0;p<2;++p) {
            render::Framebuffer view(224,192);
            render::draw_all_range_view(render::prepare_all_range_view(flight.state().pilots[p],actors,trig),view);
            text.draw_ascii("P"+std::to_string(p+1)+"  ALL-RANGE",4,4,view,14,0);
            text.draw_ascii("BOOST "+std::to_string(flight.state().pilots[p].boost_energy),4,17,view,14,0);
            if(paused || scheduled_pause) text.draw_ascii("PAUSED",80,80,view,14,0);
            for(unsigned row=0;row<192;++row) std::copy_n(view.pixels().begin()+row*224,224,
                split.pixels().begin()+row*448+p*224);
        }
        render::expand_rgba(split,rgba);
        check(SDL_UpdateTexture(surface.texture,nullptr,rgba.data(),448*4));
        check(SDL_RenderClear(surface.renderer));check(SDL_RenderTexture(surface.renderer,surface.texture,nullptr,nullptr));
        check(SDL_RenderPresent(surface.renderer));
        if(options.ticks && flight.state().ticks>=options.ticks) running=false;
        // Match the replay reader's bounded format instead of writing a file
        // that a later session cannot load.
        if(recording.is_open() && flight.state().ticks>=100000) running=false;
        if(options.ticks && frame>options.ticks*options.fps/20*4+2000)
            throw std::runtime_error("arena finite run exceeded frame budget");
        if(!options.ticks) {
            const auto duration=SDL_GetTicksNS()-started;
            const auto budget=1000000000ULL/options.fps;
            if(duration<budget) SDL_DelayNS(budget-duration);
        }
    }
    if(recording.is_open()) {recording.flush();if(!recording) throw std::runtime_error("arena recording write failed");}
    if(!options.capture.empty()) render::write_bmp(split,options.capture);
    std::cout<<"arena_ticks="<<flight.state().ticks<<" frames="<<frame<<" paused_frames="<<paused_frames
        <<" checksum="<<std::hex<<state_hash(flight.state())<<std::dec
        <<" hidden="<<options.hidden<<" renderer="<<SDL_GetRendererName(surface.renderer)<<'\n';
    if(options.ticks && flight.state().ticks!=options.ticks) return 1;
    return 0;
} catch(const std::exception& error) {
    std::cerr<<"All-range prototype: "<<error.what()<<'\n';return 1;
}
} // namespace starfox::app
