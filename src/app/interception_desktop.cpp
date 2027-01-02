#include "starfox/app/interception_desktop.hpp"
#include "starfox/app/arena_input.hpp"
#include "starfox/app/arena_touch_ui.hpp"
#include "starfox/assets/runtime_bundle.hpp"
#include "starfox/campaign/interception_pack.hpp"
#include "starfox/input/all_range_controls.hpp"
#include "starfox/input/wingman_controls.hpp"
#include "starfox/render/arena_scene.hpp"
#include "starfox/render/palette.hpp"
#include "starfox/simulation/interception_save.hpp"
#include "starfox/timing/fixed_step.hpp"
#include "starfox/state/files.hpp"
#include <cstdlib>
#include <SDL3/SDL.h>
#include <charconv>
#include <fstream>
#include <iostream>
#include <iterator>
#if defined(STARFOX_SDL_GPU_EFFECTS)
#include "starfox/render/gpu_scene.hpp"
#endif

namespace starfox::app {
namespace {
unsigned number(std::string_view text,unsigned maximum,unsigned minimum=1) {
    unsigned value{};const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
    if(parsed.ec!=std::errc{} || parsed.ptr!=text.data()+text.size() || value<minimum || value>maximum)throw std::invalid_argument("invalid interception numeric option");return value;
}
std::vector<std::uint8_t> read(const std::filesystem::path& path,std::size_t limit) {
    if(std::filesystem::file_size(path)>limit)throw std::invalid_argument("interception input exceeds size limit");
    std::ifstream input(path,std::ios::binary);if(!input)throw std::runtime_error("cannot open interception input");
    return {std::istreambuf_iterator<char>(input),{}};
}
void save(const std::filesystem::path& path,const std::vector<std::uint8_t>& bytes) {
    if(std::filesystem::exists(path))throw std::runtime_error("interception output already exists");
    std::ofstream output(path,std::ios::binary);output.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    output.flush();if(!output)throw std::runtime_error("cannot write interception save");
}
std::array<input::ButtonMask,2> keyboard() {
    using namespace input;const auto* keys=SDL_GetKeyboardState(nullptr);std::array<ButtonMask,2> masks{};
    const std::array<std::array<SDL_Scancode,8>,2> bindings{{
        {SDL_SCANCODE_LEFT,SDL_SCANCODE_RIGHT,SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_Z,SDL_SCANCODE_X,SDL_SCANCODE_C,SDL_SCANCODE_V},
        {SDL_SCANCODE_A,SDL_SCANCODE_D,SDL_SCANCODE_W,SDL_SCANCODE_S,SDL_SCANCODE_LSHIFT,SDL_SCANCODE_LCTRL,SDL_SCANCODE_SPACE,SDL_SCANCODE_F}}};
    constexpr std::array<ButtonMask,8> bits{left,right,up,down,x,y,b,a};
    for(unsigned p=0;p<2;++p)for(unsigned i=0;i<bits.size();++i)if(keys[bindings[p][i]])masks[p]|=bits[i];
    if(keys[SDL_SCANCODE_B])masks[0]|=right_shoulder;
    if(keys[SDL_SCANCODE_G])masks[1]|=right_shoulder;
    if(keys[SDL_SCANCODE_RETURN])masks[0]|=b;return masks;
}
struct Surface {
    SDL_Window* window{};SDL_Renderer* renderer{};SDL_Texture* texture{};ArenaInput input;
    bool initialized{},gpu_active{},gpu_fallback{},profile{},bounded{};std::uint64_t gpu_views{};
    std::uint64_t gpu_prepare_submit_ns{},gpu_complete_readback_ns{},first_pair_submit_ns{},first_pair_readback_ns{};
#if defined(STARFOX_SDL_GPU_EFFECTS)
    SDL_GPUDevice* device{};std::array<render::GpuScene,2> scenes;
#endif
    void release_gpu() {
#if defined(STARFOX_SDL_GPU_EFFECTS)
        for(auto& scene:scenes)scene.release_device();
        if(device)SDL_DestroyGPUDevice(device);device=nullptr;
#endif
        gpu_active=false;
    }
    ~Surface(){input.close();release_gpu();SDL_DestroyTexture(texture);SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);if(initialized)SDL_QuitSubSystem(SDL_INIT_VIDEO|SDL_INIT_GAMEPAD);}
    void start_gpu(bool fallback) {
        gpu_fallback=fallback;
        std::string reason="GPU scenes are unavailable in this build";
#if defined(STARFOX_SDL_GPU_EFFECTS)
        device=SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV|SDL_GPU_SHADERFORMAT_DXIL|SDL_GPU_SHADERFORMAT_MSL,false,nullptr);
        if(device) {
            gpu_active=true;
            std::cout<<"interception_geometry=gpu driver="<<SDL_GetGPUDeviceDriver(device)<<" composition=readback\n";return;
        }
        reason=SDL_GetError();
#endif
        if(!fallback)throw std::runtime_error("interception GPU: "+reason);
        std::cout<<"interception_geometry=software fallback="<<reason<<'\n';
    }
    void draw(const render::AllRangeView& view,render::Framebuffer& target,unsigned pilot) {
#if defined(STARFOX_SDL_GPU_EFFECTS)
        if(gpu_active) {
            std::vector<render::GpuSceneDraw> draws;draws.reserve(view.draws.size());
            for(const auto& draw:view.draws) {
                render::GpuModelDraw model{draw.shape,draw.pose,{},false};model.bounded_raster=bounded;
                draws.emplace_back(model);
            }
            auto& scene=scenes.at(pilot);
            const auto prepare_started=profile?SDL_GetTicksNS():0;
            const bool submitted=scene.render_resident(device,224,192,draws);
            const auto submitted_at=profile?SDL_GetTicksNS():0;
            const bool downloaded=submitted && scene.readback(target,nullptr);
            if(profile) {
                const auto ended=SDL_GetTicksNS();
                gpu_prepare_submit_ns+=submitted_at-prepare_started;gpu_complete_readback_ns+=ended-submitted_at;
                if(gpu_views<2){first_pair_submit_ns+=submitted_at-prepare_started;first_pair_readback_ns+=ended-submitted_at;}
            }
            if(downloaded){++gpu_views;return;}
            const auto reason=scene.status();
            if(!gpu_fallback)throw std::runtime_error("interception GPU scene: "+reason);
            release_gpu();std::cout<<"interception_geometry=software fallback="<<reason<<'\n';
        }
#endif
        render::draw_all_range_view(view,target);
    }
};
}
int run_interception_desktop(int argc,char** argv) try {
    if(argc<2)throw std::invalid_argument("usage: --interception ASSETS.BIN [--scenario PACK --hidden --ticks N --fps N --verify-demo --require-win --save NEW_FILE --load FILE --capture NEW_BMP --capture-alpha 0..1000 --no-interpolation --gpu | --auto-gpu --stalls --pause-at-frame N --pause-frames N]");
    const auto assets=std::filesystem::u8path(argv[1]);std::filesystem::path save_path,load_path,capture,scenario_path,checkpoint_path;
    bool hidden=false,verify=false,require_win=false,interpolate=true,stalls=false,sample_capture=false,gpu=false,auto_gpu=false,profile=false,bounded=false;
    unsigned ticks=0,fps=60,capture_alpha=1000,pause_at=0,pause_frames=0,touch_players=0;
    for(int i=2;i<argc;++i) {
        const std::string_view option=argv[i];
        if(option=="--hidden")hidden=true;
        else if(option=="--verify-demo")verify=true;
        else if(option=="--require-win")require_win=true;
        else if(option=="--no-interpolation")interpolate=false;
        else if(option=="--stalls")stalls=true;
        else if(option=="--gpu")gpu=true;
        else if(option=="--auto-gpu")auto_gpu=true;
        else if(option=="--profile")profile=true;
        else if(option=="--gpu-bounded")bounded=true;
        else {
            if(++i>=argc)throw std::invalid_argument("missing interception option value");
            if(option=="--touch-player")touch_players=touch_player_option(argv[i]);
            else if(option=="--ticks")ticks=number(argv[i],100000);
            else if(option=="--capture-alpha"){capture_alpha=number(argv[i],1000,0);sample_capture=true;}
            else if(option=="--pause-at-frame")pause_at=number(argv[i],1000000);
            else if(option=="--pause-frames")pause_frames=number(argv[i],10000);
            else if(option=="--fps") {fps=number(argv[i],480);if(fps<20)throw std::invalid_argument("presentation must be at least 20 FPS");}
            else if(option=="--save")save_path=std::filesystem::u8path(argv[i]);
            else if(option=="--load")load_path=std::filesystem::u8path(argv[i]);
            else if(option=="--capture")capture=std::filesystem::u8path(argv[i]);
            else if(option=="--scenario")scenario_path=std::filesystem::u8path(argv[i]);
            else if(option=="--checkpoint")checkpoint_path=std::filesystem::u8path(argv[i]);
            else throw std::invalid_argument("unknown interception option");
        }
    }
    if(verify){hidden=true;if(!ticks){ticks=2000;require_win=true;}}
    if(hidden && !ticks)throw std::invalid_argument("hidden interception run must be finite");
    if(gpu && auto_gpu)throw std::invalid_argument("choose required GPU or automatic fallback, not both");
    if(bounded && !gpu && !auto_gpu)throw std::invalid_argument("gpu-bounded requires gpu or auto-gpu");
    if(sample_capture && (!ticks || capture.empty()))throw std::invalid_argument("capture-alpha requires a finite run and capture path");
    if(bool(pause_at)!=bool(pause_frames) || ((pause_at || stalls) && !ticks))throw std::invalid_argument("pause/stall checks require a finite run and both pause options");
    if((!save_path.empty() && std::filesystem::exists(save_path)) || (!capture.empty() && std::filesystem::exists(capture)))throw std::invalid_argument("choose fresh interception output files");
    const auto bytes=read(assets,64*1024*1024);if(bytes.size()<12)throw std::invalid_argument("truncated asset companion");
    const auto manifest=std::uint32_t(bytes[8])|(std::uint32_t(bytes[9])<<8)|(std::uint32_t(bytes[10])<<16)|(std::uint32_t(bytes[11])<<24);
    auto bundle=assets::decode_runtime_bundle(bytes,manifest);
    std::optional<campaign::InterceptionPack> scenario;
    if(!scenario_path.empty()) {
        scenario=campaign::decode_interception_pack(read(scenario_path,1024*1024));
        campaign::apply(scenario->encounters,bundle.starfox_ex_rom,manifest);
        std::cout<<"interception_scenario id="<<scenario->encounters.id<<" revision="<<scenario->encounters.revision<<'\n';
    }
    const assets::RomImage rom{std::move(bundle.starfox_ex_rom)};
    const auto symbols=assets::SymbolMap::parse(bundle.starfox_ex_symbols);const auto trig=simulation::TrigTables::load(rom,symbols);
    const render::ArenaScene scene{rom,symbols};const render::ScaledTextRenderer text{rom,symbols};
    simulation::InterceptionDefinition definition;definition.fleet_start={-800,0};
    definition.threats={{1,11,{-1000,0},0,2,20},{2,11,{0,600},0,1,30},{3,12,{1000,0},160,1,60}};
    std::vector<simulation::InterceptionMission> missions{{11,{},{},std::nullopt},{12,{},{},simulation::shield_sentry_program()}};
    if(scenario){definition=scenario->strategy;missions=scenario->missions;}
    simulation::InterceptionSession game(definition,missions);
    if(!load_path.empty()) {
        game.restore(simulation::decode_interception_save(read(load_path,simulation::interception_save_limit),manifest));
        if(ticks && game.strategy().ticks>=ticks)throw std::invalid_argument("end tick must follow loaded tick");
        std::cout<<"interception_loaded tick="<<game.strategy().ticks<<'\n';
    }
    Surface ui;const auto check=[](bool ok){if(!ok)throw std::runtime_error(SDL_GetError());};
    ui.input.reserve_touch_players(touch_players);input::ArenaTouch touch{touch_players};
    check(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMEPAD)); // Prototype has no audio.
    ui.initialized=true;
    ui.profile=profile;ui.bounded=bounded;
    if(gpu || auto_gpu)ui.start_gpu(auto_gpu);
    const auto window_title="Star Fox Enhanced - "+(scenario?scenario->encounters.title:std::string("Interception prototype"));
    const int display_height=240+(touch_players?112:0);
    ui.window=SDL_CreateWindow(window_title.c_str(),896,touch_players?704:480,SDL_WINDOW_RESIZABLE|(hidden?SDL_WINDOW_HIDDEN:0));check(ui.window!=nullptr);
    ui.renderer=SDL_CreateRenderer(ui.window,"software");check(ui.renderer!=nullptr);
    check(SDL_SetRenderLogicalPresentation(ui.renderer,448,display_height,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    ui.texture=SDL_CreateTexture(ui.renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,448,display_height);check(ui.texture!=nullptr);
    check(SDL_SetTextureScaleMode(ui.texture,SDL_SCALEMODE_NEAREST));
    int count{};auto* ids=SDL_GetGamepads(&count);for(int i=0;i<count;++i)ui.input.attach(ids[i]);SDL_free(ids);
    timing::FixedStepClock clock;render::Framebuffer frame(448,display_height),arena_frame(448,192);std::vector<std::uint8_t> rgba;
    render::ArenaPresentation presentation;
    const auto observe=[&](bool snap=false) {
        if(const auto* arena=game.arena())presentation.observe(arena->state().flight,&arena->state(),game.strategy().engaged,snap,&arena->motions());
        else presentation={};
    };
    observe();
    unsigned blended_frames=0,paused_frames=0;
    std::uint64_t arena_render_ns=0,first_arena_render_ns=0,arena_render_max_ns=0,arena_frames=0;
    bool running=true,paused=!load_path.empty() && !ticks;unsigned frames=0,clears=0;std::uint16_t cursor=0;
    std::array<input::ButtonMask,2> previous_buttons{};auto previous=SDL_GetTicksNS();
    input::WingmanControls wingman_controls;
    const auto initial_tick=game.strategy().ticks;
    const auto autosave=[&] {
        if(!checkpoint_path.empty())state::write_atomic(checkpoint_path,simulation::encode_interception_save(game.snapshot(),manifest));
    };
    const auto profile_started=profile?SDL_GetTicksNS():0;
    while(running) {
        const auto started=SDL_GetTicksNS();SDL_Event event;
        while(SDL_PollEvent(&event)) {
            ui.input.note_event(event);
            arena_touch_event(touch,event,ui.renderer,448,display_height,240);
            if(event.type==SDL_EVENT_QUIT)running=false;
            else if(event.type==SDL_EVENT_GAMEPAD_ADDED)ui.input.attach(event.gdevice.which);
            else if(event.type==SDL_EVENT_GAMEPAD_REMOVED)ui.input.detach(event.gdevice.which);
            else if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST && !hidden)paused=true;
            else if(event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if(event.key.scancode==SDL_SCANCODE_ESCAPE)running=false;
                if(event.key.scancode==SDL_SCANCODE_P)paused=!paused;
            }
        }
        if(!running)break;
        const auto sampled=ui.input.sample(merge_arena_touch(touch,keyboard()));
        if(!verify && sampled.pause_pressed) {
            if(!ticks && (game.strategy().won || game.strategy().lost))break;
            paused=!paused;
        }
        ++frames;auto elapsed=std::chrono::nanoseconds{started-previous};previous=started;
        if(ticks) {
            elapsed=std::chrono::nanoseconds{std::uint64_t(frames)*1000000000/fps-std::uint64_t(frames-1)*1000000000/fps};
            if(stalls && frames%73==0)elapsed=std::chrono::milliseconds{200};
        }
        const bool frozen=paused || (pause_at && frames>=pause_at && frames-pause_at<pause_frames);
        double render_alpha=1;
        if(frozen){++paused_frames;clock.reset();ui.input.discard_pending_actions();observe(true);}
        else {
            const auto batch=clock.advance(elapsed);render_alpha=batch.interpolation_alpha;
            for(unsigned n=batch.simulation_steps;n>0;--n) {
            if(game.strategy().won || game.strategy().lost || (ticks && game.strategy().ticks>=ticks))break;
            auto held=ui.input.consume_tick();std::array<simulation::AllRangeControls,2> controls{input::all_range_controls(held[0]),input::all_range_controls(held[1])};
            std::array<bool,2> firing{bool(held[0]&input::b),bool(held[1]&input::b)};
            if(!game.arena()) {
                std::vector<std::uint16_t> available;
                for(std::size_t i=0;i<game.strategy().contacts.size();++i)if(game.strategy().contacts[i].status==simulation::ThreatStatus::approaching)available.push_back(game.strategy().definition.threats[i].id);
                auto found=std::find(available.begin(),available.end(),cursor);if(found==available.end() && !available.empty()){cursor=available.front();found=available.begin();}
                if(verify) {
                    const std::uint16_t wanted=game.strategy().contacts[0].status==simulation::ThreatStatus::approaching?1:3;
                    held={};
                    if(game.strategy().ticks%2 && std::find(available.begin(),available.end(),wanted)!=available.end())
                        held[0]=cursor==wanted?input::b:input::right;
                    if(game.strategy().definition.crew && game.strategy().ticks==1)held[0]|=input::a;
                    if(game.strategy().definition.crew && game.strategy().ticks==2)held[1]|=input::a;
                }
                if(!available.empty())for(unsigned p=0;p<2;++p) {
                    const auto pressed=held[p]&~previous_buttons[p];
                    if(pressed&(input::left|input::right)) {
                        const auto index=static_cast<std::size_t>(found-available.begin());
                        cursor=available[(index+((pressed&input::right)?1:available.size()-1))%available.size()];break;
                    }
                    if(pressed&input::b){game.select(cursor);break;}
                }
            } else if(verify) {
                controls={};firing={true,true};const auto step=game.arena()->state().flight.ticks;
                if(game.strategy().definition.lock_on)for(auto& control:controls) {
                    control.transform=step==0;control.brake=true;control.lock=true;
                } else if(game.arena()->state().boss_program)for(unsigned p=0;p<2;++p) {
                    controls[p].transform=step==0;controls[p].brake=step>=15;
                    if(step>=15 && step<23+p)controls[p].pitch=-1;
                } else controls[0].brake=true;
            }
            if(game.strategy().definition.crew) {
                const auto switches=wingman_controls.sample(held,!game.arena());
                for(unsigned p=0;p<2;++p) {
                    if(switches[p])game.switch_wingman(p);
                    if(!wingman_controls.allow_transform(p))controls[p].transform=false;
                }
            }
            previous_buttons=held;
            const auto engaged_before=game.strategy().engaged;
            const auto result=game.tick(controls,firing,trig);
            observe();
            if(result) {
                if(result->outcome==simulation::InterceptionOutcome::cleared) {
                    ++clears;if(verify && (!result->damage[0] || !result->damage[1]))throw std::runtime_error("interception clear lacks two-player contribution");
                }
                std::cout<<"interception_event tick="<<game.strategy().ticks<<" kind="<<unsigned(result->outcome)<<" threat="<<result->threat<<" damage="<<result->damage[0]<<','<<result->damage[1]<<'\n';
            }
            if(result || game.strategy().engaged!=engaged_before || game.strategy().ticks%100==0)autosave();
            }
        }
        frame.clear(0);
        if(game.arena()) {
            const auto render_started=profile?SDL_GetTicksNS():0;
            const auto& arena=*game.arena();
            const bool terminal=game.strategy().won || game.strategy().lost;
            if(terminal)observe(true);
            if(ticks && game.strategy().ticks>=ticks)render_alpha=capture_alpha/1000.;
            if(!interpolate || frozen || terminal)render_alpha=1;
            const auto visual=presentation.sample(render_alpha);
            if(visual.previous && render_alpha<1 && (visual.blend_pilot[0] || visual.blend_pilot[1]))++blended_frames;
            scene.draw(arena.state().flight,&arena.state(),trig,arena_frame,frozen,{},
                [&](const auto& view,auto& target,unsigned pilot){ui.draw(view,target,pilot);},&visual,{},
                {simulation::active_pilot_name(game.strategy(),0),simulation::active_pilot_name(game.strategy(),1)});
            std::copy(arena_frame.pixels().begin(),arena_frame.pixels().end(),frame.pixels().begin());
            if(profile) {
                const auto elapsed_render=SDL_GetTicksNS()-render_started;
                if(!arena_frames)first_arena_render_ns=elapsed_render;
                ++arena_frames;arena_render_ns+=elapsed_render;arena_render_max_ns=std::max(arena_render_max_ns,elapsed_render);
            }
        } else {
            const bool crew_enabled=game.strategy().definition.crew.has_value();
            text.draw_ascii("INTERCEPTION - SHARED FLEET",8,6,frame,14,0);
            auto low=game.strategy().definition.home,high=low;
            const auto include=[&](simulation::StrategyPoint p){for(unsigned axis=0;axis<2;++axis){low[axis]=std::min(low[axis],p[axis]);high[axis]=std::max(high[axis],p[axis]);}};
            include(game.strategy().definition.fleet_start);
            for(const auto& threat:game.strategy().definition.threats)include(threat.start);
            const simulation::StrategyPoint center{(low[0]+high[0])/2,(low[1]+high[1])/2};
            const int extent=std::max({1200,(high[0]-low[0]+1)/2,(high[1]-low[1]+1)/2});
            const auto marker=[&](simulation::StrategyPoint point,std::uint8_t ink,unsigned radius) {
                const int x=120+(point[0]-center[0])*100/extent,y=(crew_enabled?84:92)+(point[1]-center[1])*(crew_enabled?45:55)/extent;
                for(int dy=-int(radius);dy<=int(radius);++dy)for(int dx=-int(radius);dx<=int(radius);++dx)if(std::abs(dx)+std::abs(dy)<=int(radius))frame.set(x+dx,y+dy,ink);
                return std::array{x,y};
            };
            const auto home_marker=marker(game.strategy().definition.home,14,5),fleet=marker(game.strategy().fleet,14,3);
            text.draw_ascii("HOME",std::clamp(home_marker[0]-10,8,200),home_marker[1]+10,frame,14,0);
            text.draw_ascii("FLEET",std::clamp(fleet[0]-10,8,200),fleet[1]-16,frame,14,0);
            text.draw_ascii("THREAT / ARRIVAL / DAMAGE",244,24,frame,14,0);
            const auto& threats=game.strategy().definition.threats;
            const auto selected=std::find_if(threats.begin(),threats.end(),[&](const auto& t){return t.id==cursor;});
            constexpr std::size_t rows=5;
            const auto first=selected==threats.end()?0:std::size_t(selected-threats.begin())/rows*rows;
            for(std::size_t i=0;i<game.strategy().contacts.size();++i) {
                const auto& contact=game.strategy().contacts[i];const auto& threat=game.strategy().definition.threats[i];
                std::string label=contact.status==simulation::ThreatStatus::destroyed?"CLEAR":"HIT";
                if(contact.status==simulation::ThreatStatus::dormant)label="WAIT "+std::to_string((threat.launch_tick-game.strategy().ticks+19)/20)+"S";
                if(contact.status==simulation::ThreatStatus::approaching) {
                    const auto position=marker(contact.position,threat.id==cursor?15:14,threat.id==cursor?4:2);
                    if(threats.size()<=12 || threat.id==cursor)text.draw_ascii(std::to_string(threat.id),position[0]-10,position[1]-5,frame,14,0);
                    const auto& home=game.strategy().definition.home;
                    const auto distance=std::max(std::abs(contact.position[0]-home[0]),std::abs(contact.position[1]-home[1]));
                    label=std::to_string((distance+threat.speed*20-1)/(threat.speed*20))+"S  -"+std::to_string(threat.damage);
                }
                if(i>=first && i<first+rows)text.draw_ascii(std::string(threat.id==cursor?"SEL ":"    ")+std::to_string(threat.id)+" "+label,244,42+int(i-first)*(crew_enabled?20:22),frame,14,0);
            }
            if(threats.size()>rows)text.draw_ascii("PAGE "+std::to_string(first/rows+1)+"/"+std::to_string((threats.size()+rows-1)/rows),244,crew_enabled?136:150,frame,14,0);
            text.draw_ascii("LEFT/RIGHT TARGET  FIRE CONFIRM",8,crew_enabled?150:166,frame,14,0);
            if(crew_enabled)for(unsigned p=0;p<2;++p) {
                const auto ships=simulation::active_ships(game.strategy());
                const auto& reserve=game.strategy().definition.crew->names[p+(game.strategy().reserve_selected[p]?0:2)];
                text.draw_ascii("P"+std::to_string(p+1)+" "+std::string(simulation::active_pilot_name(game.strategy(),p))+" "+std::string(simulation::handling(ships[p]).name),8+224*p,164,frame,14,0);
                const std::string hint=game.strategy().won || game.strategy().lost?"RESERVE ":p?"F:SWAP TO ":"V:SWAP TO ";
                text.draw_ascii(hint+reserve,8+224*p,178,frame,14,0);
            }
        }
        text.draw_ascii("HOME "+std::to_string(game.strategy().home_health)+"  TIME "+std::to_string(game.strategy().ticks/20)+"  TARGET "+std::to_string(game.strategy().selected),8,196,frame,14,0);
        text.draw_ascii(game.strategy().won?"SECTOR SECURED - START/ESC EXIT":game.strategy().lost?"HOME LOST - START/ESC EXIT":frozen?"PAUSED - P/START TO RESUME":game.strategy().definition.crew && !game.arena()?"P/START PAUSE  V/F SWAP  ESC EXIT":"P/START PAUSE  V/F TRANSFORM  ESC EXIT",8,218,frame,14,0);
        draw_arena_touch(touch,text,frame,240,!game.arena(),game.strategy().definition.crew.has_value(),
            game.strategy().won || game.strategy().lost?ArenaTouchAction::exit:
            frozen?ArenaTouchAction::resume:ArenaTouchAction::pause);
        render::expand_rgba(frame,rgba);check(SDL_UpdateTexture(ui.texture,nullptr,rgba.data(),448*4));
        check(SDL_RenderClear(ui.renderer));check(SDL_RenderTexture(ui.renderer,ui.texture,nullptr,nullptr));check(SDL_RenderPresent(ui.renderer));
        if(ticks && (game.strategy().ticks>=ticks || game.strategy().won || game.strategy().lost))running=false;
        if(ticks && frames>ticks*fps/20*4+2000+pause_frames)throw std::runtime_error("interception frame budget exceeded");
        if(!ticks){const auto spent=SDL_GetTicksNS()-started;const auto budget=1000000000ULL/fps;if(spent<budget)SDL_DelayNS(budget-spent);}
    }
    const auto profile_loop_ns=profile?SDL_GetTicksNS()-profile_started:0;
    const auto checkpoint=simulation::encode_interception_save(game.snapshot(),manifest);
    if(game.strategy().ticks>initial_tick)autosave();
    if(!save_path.empty())save(save_path,checkpoint);
    if(!capture.empty())render::write_bmp(frame,capture);
    std::uint64_t hash=0;for(unsigned i=0;i<8;++i)hash|=std::uint64_t(checkpoint[checkpoint.size()-8+i])<<(i*8);
    std::cout<<"interception_final ticks="<<game.strategy().ticks<<" won="<<game.strategy().won<<" lost="<<game.strategy().lost<<" home="<<game.strategy().home_health<<" clears="<<clears<<" state="<<std::hex<<hash<<std::dec<<" hidden="<<hidden<<'\n';
    std::cout<<std::dec<<"interception_presentation blended_frames="<<blended_frames<<" paused_frames="<<paused_frames<<" interpolation="<<interpolate<<'\n';
    std::cout<<"interception_gpu views="<<ui.gpu_views<<" active="<<ui.gpu_active<<" bounded="<<ui.bounded<<'\n';
    if(profile)std::cout<<"interception_profile frames="<<frames<<" loop_ns="<<profile_loop_ns<<" arena_frames="<<arena_frames
        <<" arena_render_ns="<<arena_render_ns<<" first_arena_render_ns="<<first_arena_render_ns<<" max_arena_render_ns="<<arena_render_max_ns<<'\n';
    if(profile)std::cout<<"interception_gpu_profile prepare_submit_ns="<<ui.gpu_prepare_submit_ns<<" complete_readback_ns="<<ui.gpu_complete_readback_ns
        <<" first_pair_submit_ns="<<ui.first_pair_submit_ns<<" first_pair_readback_ns="<<ui.first_pair_readback_ns<<'\n';
    return require_win && !game.strategy().won?1:0;
} catch(const std::exception& error){std::cerr<<"Interception prototype: "<<error.what()<<'\n';return 1;}

int run_interception_library(const std::filesystem::path& assets,const std::filesystem::path& scenario,
    const std::filesystem::path& data,bool resume,unsigned touch_players) {
    if(touch_players>3)throw std::invalid_argument("Invalid strategic touch ownership");
    const auto utf8=[](const auto& path){const auto value=path.u8string();return std::string(value.begin(),value.end());};
    const auto checkpoint=data/"interception-checkpoint.sfe";
    std::vector<std::string> options{"--interception",utf8(assets),"--scenario",utf8(scenario),"--checkpoint",utf8(checkpoint)};
    constexpr std::array touch_names{"none","1","2","both"};
    options.push_back("--touch-player");options.push_back(touch_names[touch_players]);
    if(resume){options.push_back("--load");options.push_back(utf8(checkpoint));}
    if(std::getenv("STARFOX_TEST_FRAMES")) {
        options.push_back("--hidden");options.push_back("--ticks");
        const auto* limit=std::getenv("STARFOX_TEST_INTERCEPTION_TICKS");options.push_back(limit?limit:"20");
        if(std::getenv("STARFOX_TEST_INTERCEPTION_VERIFY"))options.push_back("--verify-demo");
    }
    std::vector<char*> args;for(auto& option:options)args.push_back(option.data());
    std::cout<<"interception_library resume="<<resume<<" touch_players="<<touch_players<<" data="<<utf8(data)<<'\n';
    return run_interception_desktop(static_cast<int>(args.size()),args.data());
}
}
