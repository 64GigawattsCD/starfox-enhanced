#include "starfox/app/all_range_desktop.hpp"
#include "starfox/app/arena_input.hpp"
#include "starfox/input/arena_aim.hpp"
#include "starfox/app/arena_touch_ui.hpp"
#include "starfox/assets/runtime_bundle.hpp"
#include "starfox/assets/shape_decoder.hpp"
#include "starfox/input/all_range_controls.hpp"
#include "starfox/input/coop_replay.hpp"
#include "starfox/render/all_range_view.hpp"
#include "starfox/render/arena_scene.hpp"
#include "starfox/render/palette.hpp"
#include "starfox/render/scaled_text_renderer.hpp"
#if defined(STARFOX_SDL_GPU_EFFECTS)
#include "starfox/render/gpu_scene.hpp"
#endif
#include "starfox/timing/fixed_step.hpp"
#include "starfox/simulation/arena_combat.hpp"
#include "starfox/simulation/arena_save.hpp"
#include "starfox/simulation/arena_room.hpp"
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
    simulation::ArenaShips ships{};bool ships_selected{},lock_on{};
    unsigned touch_players{};
    std::filesystem::path assets, replay, record, capture, lifecycle_captures, save, load;
    unsigned ticks{}, fps{60}, pause_at{}, pause_frames{}, require_respawn{}, capture_alpha{1000};
    bool ground_pair{},mechs{},hidden{}, stalls{}, boss{}, require_clear{}, retry_on_clear{}, gpu{}, terrain{}, interior_room{}, pulse_sentry{}, patrol_sentry{}, shield_sentry{}, sample_capture{};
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
        "[--boss --require-clear --lock-on] [--pulse-sentry | --patrol-sentry | --shield-sentry] [--interior-room | --mechs | --ground-pair] [--terrain-hills] [--gpu] [--require-respawn 1|2|3] [--lifecycle-captures NEW_DIRECTORY] "
        "[--p1-ship balanced|interceptor|sentinel --p2-ship balanced|interceptor|sentinel] [--retry-on-clear] [--save NEW_FILE] [--load FILE] [--fps 20..480] [--capture FILE.bmp] [--capture-alpha 0..1000] [--stalls] [--pause-at-frame N --pause-frames N]");
    Options options;options.assets=argv[1];
    for (int index=2;index<argc;++index) {
        const std::string_view option=argv[index];
        if (option=="--hidden") options.hidden=true;
        else if (option=="--stalls") options.stalls=true;
        else if (option=="--boss") options.boss=true;
        else if (option=="--gpu") options.gpu=true;
        else if (option=="--lock-on") options.lock_on=true;
        else if (option=="--terrain-hills") options.terrain=true;
        else if (option=="--ground-pair") options.ground_pair=true;
        else if (option=="--mechs") options.mechs=true;
        else if (option=="--interior-room") options.interior_room=true;
        else if (option=="--shield-sentry") options.shield_sentry=true;
        else if (option=="--patrol-sentry") options.patrol_sentry=true;
        else if (option=="--pulse-sentry") options.pulse_sentry=true;
        else if (option=="--require-clear") options.require_clear=true;
        else if (option=="--retry-on-clear") options.retry_on_clear=true;
        else {
            if (++index>=argc) throw std::invalid_argument("missing arena option value");
            const std::string_view value=argv[index];
            if(option=="--touch-player")options.touch_players=touch_player_option(value);
            else if (option=="--ticks") options.ticks=number(value,1,100000);
            else if (option=="--fps") options.fps=number(value,20,480);
            else if (option=="--pause-at-frame") options.pause_at=number(value,1,1000000);
            else if (option=="--pause-frames") options.pause_frames=number(value,1,1000);
            else if (option=="--replay") options.replay=value;
            else if (option=="--record") options.record=value;
            else if (option=="--capture") options.capture=value;
            else if (option=="--capture-alpha") {options.capture_alpha=number(value,0,1000);options.sample_capture=true;}
            else if(option=="--p1-ship" || option=="--p2-ship") {
                const auto ship=value=="balanced"?simulation::ArenaShip::balanced:value=="interceptor"?simulation::ArenaShip::interceptor:value=="sentinel"?simulation::ArenaShip::sentinel:static_cast<simulation::ArenaShip>(255);
                static_cast<void>(simulation::handling(ship));options.ships[option=="--p1-ship"?0:1]=ship;options.ships_selected=true;
            }
            else if (option=="--save") options.save=value;
            else if (option=="--load") options.load=value;
            else if (option=="--lifecycle-captures") options.lifecycle_captures=value;
            else if (option=="--require-respawn") options.require_respawn=number(value,1,3);
            else throw std::invalid_argument("unknown arena option: "+std::string(option));
        }
    }
    if(options.ships_selected && !options.load.empty())throw std::invalid_argument("saved arena sessions own both ship classes");
    if(options.lock_on && (!options.boss || !options.load.empty()))throw std::invalid_argument("lock-on requires a fresh boss session; saves own targeting mode");
    if (!options.replay.empty() && !options.record.empty())
        throw std::invalid_argument("arena replay and recording are mutually exclusive");
    if(!options.load.empty() && (!options.record.empty() || options.retry_on_clear))
        throw std::invalid_argument("loaded arena sessions cannot record or run automatic retry checks");
    if(options.terrain && !options.load.empty())
        throw std::invalid_argument("terrain-hills starts a fresh arena; terrain saves carry their own grid");
    if(options.ground_pair && (!options.boss || options.mechs || options.terrain || options.interior_room || !options.load.empty()))
        throw std::invalid_argument("ground-pair requires a fresh flat boss session");
    if(options.mechs && (!options.boss || options.terrain || options.interior_room || !options.load.empty()))
        throw std::invalid_argument("mechs requires a fresh flat boss session; saves own chassis layout");
    if(options.interior_room && (!options.boss || options.terrain || !options.load.empty()))
        throw std::invalid_argument("interior-room requires a fresh flat --boss session; saved interiors load their own layout");
    if((options.pulse_sentry || options.patrol_sentry || options.shield_sentry) && (!options.boss || !options.load.empty() || (unsigned(options.pulse_sentry)+unsigned(options.patrol_sentry)+unsigned(options.shield_sentry)>1)))
        throw std::invalid_argument("pulse-sentry requires a fresh --boss session; saves own the program");
    if(options.require_clear && !options.boss) throw std::invalid_argument("arena clear check requires --boss");
    if((options.require_respawn || !options.lifecycle_captures.empty() || options.retry_on_clear)
        && (!options.boss || (!options.ticks && options.replay.empty())))
        throw std::invalid_argument("arena lifecycle/retry checks require a finite boss session");
    if(options.retry_on_clear && (options.replay.empty() || !options.lifecycle_captures.empty()))
        throw std::invalid_argument("retry check requires replay and no lifecycle capture directory");
    if (bool(options.pause_at)!=bool(options.pause_frames))
        throw std::invalid_argument("arena scheduled pause needs both options");
    if (options.hidden && !options.ticks && options.replay.empty())
        throw std::invalid_argument("hidden arena runs must be finite");
    if ((options.stalls || options.pause_at) && !options.ticks && options.replay.empty())
        throw std::invalid_argument("arena timing faults require a finite test");
    if(options.sample_capture && (options.capture.empty() || (!options.ticks && options.replay.empty())))
        throw std::invalid_argument("capture-alpha requires a finite run and capture path");
    return options;
}
struct Surface {
    SDL_Window* window{};SDL_Renderer* renderer{};SDL_Texture* texture{};
#if defined(STARFOX_SDL_GPU_EFFECTS)
    SDL_GPUDevice* device{};
    std::array<render::GpuScene,2> scenes;
#endif
    ArenaInput input;
    ~Surface() {
        input.close();
#if defined(STARFOX_SDL_GPU_EFFECTS)
        for(auto& scene:scenes) scene.release_device();
        if(device) SDL_DestroyGPUDevice(device);
#endif
        SDL_DestroyTexture(texture);SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);
        SDL_Quit();
    }
    void draw(const render::AllRangeView& prepared,render::Framebuffer& target,unsigned pilot,bool gpu) {
        if(!gpu) {render::draw_all_range_view(prepared,target);return;}
#if defined(STARFOX_SDL_GPU_EFFECTS)
        std::vector<render::GpuSceneDraw> draws;
        draws.reserve(prepared.draws.size());
        for(const auto& draw:prepared.draws)
            draws.emplace_back(render::GpuModelDraw{draw.shape,draw.pose,{},false});
        auto& scene=scenes.at(pilot);
        if(!scene.render_resident(device,224,192,draws) || !scene.readback(target,nullptr))
            throw std::runtime_error("arena GPU scene: "+scene.status());
#else
        throw std::runtime_error("arena GPU scenes are unavailable in this build");
#endif
    }
    void add(SDL_JoystickID id) {input.attach(id);}
    void remove(SDL_JoystickID id) {input.detach(id);}
};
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
    if(keys[SDL_SCANCODE_C]) result[0]|=b;
    if(keys[SDL_SCANCODE_SPACE]) result[1]|=b;
    if(keys[SDL_SCANCODE_V]) result[0]|=a;
    if(keys[SDL_SCANCODE_F]) result[1]|=a;
    if(keys[SDL_SCANCODE_B]) result[0]|=right_shoulder;
    if(keys[SDL_SCANCODE_G]) result[1]|=right_shoulder;
    const std::array<std::array<SDL_Scancode,4>,2> aiming{{
        {SDL_SCANCODE_J,SDL_SCANCODE_L,SDL_SCANCODE_I,SDL_SCANCODE_K},
        {SDL_SCANCODE_KP_4,SDL_SCANCODE_KP_6,SDL_SCANCODE_KP_8,SDL_SCANCODE_KP_2}}};
    constexpr std::array<ButtonMask,4> aim_masks{aim_left,aim_right,aim_up,aim_down};
    for(unsigned p=0;p<2;++p)for(unsigned k=0;k<4;++k)if(keys[aiming[p][k]])result[p]|=aim_masks[k];
    return result;
}
std::uint64_t state_hash(const simulation::AllRangeState& state,const simulation::ArenaCombatState* combat=nullptr) {
    std::uint64_t hash=14695981039346656037ULL;
    const auto word=[&](std::uint64_t value) {for(unsigned b=0;b<8;++b) {hash^=(value>>(b*8))&255;hash*=1099511628211ULL;}};
    word(state.ticks);
    if(state.pilots[0].ship!=simulation::ArenaShip::balanced || state.pilots[1].ship!=simulation::ArenaShip::balanced) {word(0x53484950);for(const auto& p:state.pilots)word(static_cast<unsigned>(p.ship));}
    for(const auto& pilot:state.pilots) {
        for(auto coordinate:pilot.position) word(static_cast<std::uint32_t>(coordinate));
        word(pilot.yaw);word(static_cast<std::uint16_t>(pilot.pitch));word(static_cast<std::uint16_t>(pilot.bank));
        word(pilot.speed);word(pilot.boost_energy);word(pilot.active);
    }
    if(std::any_of(state.pilots.begin(),state.pilots.end(),[](const auto& p) {
        return p.vehicle!=simulation::ArenaVehicle::flight || p.transform_held;
    })) {
        word(0x57414c4b); // Keep historical flight-only replay checksums unchanged.
        for(const auto& pilot:state.pilots) {word(static_cast<unsigned>(pilot.vehicle));word(pilot.transform_held);}
    }
    if(!state.terrain.flat()) {
        word(0x54455252);
        for(auto height:state.terrain.elevations) word(height);
    }
    if(!state.interior.solids.empty()) {
        word(0x494e5452);word(state.interior.solids.size());
        for(const auto& solid:state.interior.solids) {
            word(solid.id);
            for(auto value:solid.minimum)word(static_cast<std::uint32_t>(value));
            for(auto value:solid.maximum)word(static_cast<std::uint32_t>(value));
        }
    }
    if(combat) {
        word(combat->boss_health);word(combat->boss_delay);word(combat->boss_target);word(combat->clear_tick);word(combat->lost);
        for(unsigned p=0;p<2;++p) {
            word(combat->health[p]);word(combat->invulnerability[p]);word(combat->respawn[p]);word(combat->fire_delay[p]);
            word(combat->reserves[p]);word(combat->damage_dealt[p]);word(combat->damage_received[p]);word(combat->shots_fired[p]);
        }
        for(const auto& shot:combat->shots) {
            word(shot.life);word(shot.owner);
            for(auto v:shot.position) word(static_cast<std::uint32_t>(v));
            for(auto v:shot.velocity) word(static_cast<std::uint32_t>(v));
        }
    }
    if(combat && combat->boss_program) {
        word(0x42505247);word(combat->boss_program->phases.size());
        for(const auto& p:combat->boss_program->phases) {word(p.id);word(p.health);word(p.windup);word(p.recovery);word(p.speed);word(p.spread);word(p.shots);word(p.recovery_only);}
        word(combat->boss_runtime.phase);word(static_cast<unsigned>(combat->boss_runtime.stage));word(combat->boss_runtime.locked_player);
        for(auto v:combat->boss_runtime.aim)word(static_cast<std::uint32_t>(v));
        if(combat->boss_program->patrol) {
            word(0x50415452);word(combat->boss_program->patrol->extent);word(combat->boss_program->patrol->period);
        }
        if(!combat->boss_program->weak_points.empty()) {
            word(0x57504e54);word(combat->boss_program->weak_points.size());
            for(unsigned i=0;i<combat->boss_program->weak_points.size();++i) {
                const auto& part=combat->boss_program->weak_points[i];word(part.id);word(part.health);word(part.radius);
                for(auto v:part.offset)word(static_cast<std::uint16_t>(v));word(combat->weak_point_health[i]);
            }
        }
    }
    if(combat && combat->lock_on) {
        word(0x4c4f434b);for(const auto& lock:combat->locks){word(lock.target);word(lock.charge);}
        for(const auto& shot:combat->shots)word(shot.lock_target);
    }
    if(combat && combat->mechs) {word(0x4d454348);for(auto byte:simulation::encode_arena_save(*combat,0))word(byte);}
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
    const render::ArenaScene scene{rom,symbols};
    simulation::ArenaTerrain terrain;
    if(options.terrain) for(unsigned z=0;z<9;++z)for(unsigned x=0;x<9;++x) {
        // Original preview hills, with different slopes along X and Z.
        terrain.elevations[z*9+x]=static_cast<std::uint16_t>((4-std::abs(static_cast<int>(x)-4))*48
            +(4-std::abs(static_cast<int>(z)-4))*64);
    }
    simulation::AllRangeFlight flight{2,{},terrain,{},options.ships};
    auto initial=flight.state();initial.pilots[1].yaw=32768;flight.restore(initial);
    std::vector<simulation::DockSite> mech_sites;
    if(options.mechs) {
        simulation::DockSite site{{10,simulation::DockBodyKind::mech,100}};
        site.position={-48,-104,-1400};site.half_extent={32,104,32};
        site.socket_offset={0,-152,0};site.egress_offset={0,-224,0};mech_sites.push_back(site);
        site.body.id=20;site.position[0]=48;mech_sites.push_back(site);
    }
    std::optional<std::array<simulation::DockPoint,2>> ground_entry;
    if(options.ground_pair) {
        simulation::DockSite mech{{10,simulation::DockBodyKind::mech,100}},tank{{20,simulation::DockBodyKind::tank,100}};
        mech.position={-48,-104,-1400};mech.half_extent={32,104,32};mech.socket_offset={0,-112,0};mech.egress_offset={0,-224,0};mech.capture_half_extent=48;
        tank.position={48,-32,-1400};tank.half_extent={48,32,48};tank.socket_offset={0,-40,0};tank.egress_offset={0,-128,0};tank.capture_half_extent=48;
        mech_sites={mech,tank};ground_entry=std::array<simulation::DockPoint,2>{{{-48*256,-256*256,-1400*256},{48*256,-112*256,-1400*256}}};
    }
    simulation::ArenaCombat combat{terrain,options.interior_room?simulation::training_interior():simulation::ArenaInterior{},
        options.shield_sentry?std::optional{simulation::shield_sentry_program()}:options.patrol_sentry?std::optional{simulation::patrol_sentry_program()}:options.pulse_sentry?std::optional{simulation::pulse_sentry_program()}:std::nullopt,options.ships,options.lock_on,mech_sites,ground_entry};
    const auto current=[&]() -> const simulation::AllRangeState& {return options.boss?combat.state().flight:flight.state();};
    if(!options.load.empty()) {
        if(std::filesystem::file_size(options.load)>simulation::arena_save_limit)
            throw std::invalid_argument("arena save exceeds size bound");
        std::ifstream saved(options.load,std::ios::binary);
        if(!saved) throw std::runtime_error("cannot open arena save");
        const std::vector<std::uint8_t> saved_bytes{std::istreambuf_iterator<char>(saved),{}};
        const auto restored=simulation::decode_arena_save(saved_bytes,manifest,options.boss);
        if(options.boss) combat.restore(std::get<simulation::ArenaCombatState>(restored));
        else flight.restore(std::get<simulation::AllRangeState>(restored));
        if(options.ticks && current().ticks>=options.ticks)
            throw std::invalid_argument("arena end tick must follow loaded tick");
        std::cout<<"arena_loaded tick="<<current().ticks<<'\n';
    }
    std::string replay_identity=options.boss && combat.state().boss_program
        ?simulation::arena_boss_replay_identity(*combat.state().boss_program):options.boss?"ALL_RANGE_BOSS_V1":"ALL_RANGE_V1";
    if(current().pilots[0].ship!=simulation::ArenaShip::balanced || current().pilots[1].ship!=simulation::ArenaShip::balanced)
        replay_identity+="_SHIPS_V1_"+std::to_string(static_cast<unsigned>(current().pilots[0].ship))+"_"+std::to_string(static_cast<unsigned>(current().pilots[1].ship));
    if(options.boss && combat.state().lock_on)replay_identity+="_LOCK_V1";
    if(options.boss && combat.state().mechs) {
        const auto& sites=combat.state().mechs->sites;
        replay_identity+=std::any_of(sites.begin(),sites.end(),[](const auto& site){return site.body.kind==simulation::DockBodyKind::tank;})?"_GROUND_V1":"_MECHS_V1";
    }
    input::CoopReplay replay;
    if(!options.replay.empty()) {
        replay=input::load_coop_replay(options.replay,replay_identity,manifest);
        if(!options.ticks)options.ticks=static_cast<unsigned>(replay.size());
        if(options.ticks>replay.size())throw std::invalid_argument("arena replay too short");
    }
    if(!options.load.empty() && options.ticks && current().ticks>=options.ticks)
        throw std::invalid_argument("arena end tick must follow loaded tick");
    if(!options.save.empty() && std::filesystem::exists(options.save))
        throw std::invalid_argument("arena save destination already exists");
    std::ofstream recording;
    if(!options.record.empty()) {
        if(std::filesystem::exists(options.record)) throw std::invalid_argument("arena recording already exists");
        recording.open(options.record);
        if(!recording) throw std::runtime_error("cannot create arena recording");
        recording<<"SFE_COOP_INPUT_V1 "<<replay_identity<<' '<<manifest<<'\n';
    }
    if(!options.capture.empty() && std::filesystem::exists(options.capture))
        throw std::invalid_argument("arena capture already exists");
    if(!options.lifecycle_captures.empty()) {
        if(std::filesystem::exists(options.lifecycle_captures)) throw std::invalid_argument("arena lifecycle directory already exists");
        std::filesystem::create_directories(options.lifecycle_captures);
    }
    Surface surface;
    surface.input.reserve_touch_players(options.touch_players);
    input::ArenaTouch touch{options.touch_players};
    const render::ScaledTextRenderer touch_text{rom,symbols};
    const auto check=[](bool value){if(!value) throw std::runtime_error(SDL_GetError());};
    // No audio initialization: this experimental arena has no authored audio.
    check(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMEPAD));
    if(options.gpu) {
#if defined(STARFOX_SDL_GPU_EFFECTS)
        surface.device=SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV|SDL_GPU_SHADERFORMAT_DXIL|SDL_GPU_SHADERFORMAT_MSL,false,nullptr);
        check(surface.device!=nullptr);
        std::cout<<"arena_geometry=gpu driver="<<SDL_GetGPUDeviceDriver(surface.device)<<" composition=readback\n";
#else
        throw std::runtime_error("arena GPU scenes are unavailable in this build");
#endif
    }
    const int display_height=192+(options.touch_players?112:0);
    surface.window=SDL_CreateWindow("Star Fox Enhanced - All-range prototype",1120,options.touch_players?760:480,
        SDL_WINDOW_RESIZABLE|(options.hidden?SDL_WINDOW_HIDDEN:0));check(surface.window!=nullptr);
    surface.renderer=SDL_CreateRenderer(surface.window,"software");check(surface.renderer!=nullptr);
    check(SDL_SetRenderLogicalPresentation(surface.renderer,448,display_height,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    surface.texture=SDL_CreateTexture(surface.renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,448,display_height);
    check(surface.texture!=nullptr);check(SDL_SetTextureScaleMode(surface.texture,SDL_SCALEMODE_NEAREST));
    int count{};auto* ids=SDL_GetGamepads(&count);
    for(int i=0;i<count;++i) surface.add(ids[i]);SDL_free(ids);
    timing::FixedStepClock clock;
    render::Framebuffer split(448,192);
    render::Framebuffer touch_display(448,display_height);
    std::vector<std::uint8_t> rgba;
    bool running=true,paused=!options.load.empty() && !options.ticks;
    unsigned frame{},paused_frames{},retries{};
    std::array<unsigned,2> downs{},respawns{};
    std::array<bool,4> pending_capture{},captured{};
    const bool live_retry=options.boss && !options.ticks && replay.empty() && !recording.is_open();
    render::ArenaPresentation presentation;
    presentation.observe(current(),options.boss?&combat.state():nullptr,0,false,options.boss?&combat.motions():&flight.motions());
    auto previous=SDL_GetTicksNS();
    while(running) {
        const auto started=SDL_GetTicksNS();
        bool retry_requested=options.retry_on_clear && combat.state().clear_tick && !retries;
        SDL_Event event;
        touch.set_tank_aim((combat.occupied_body_kind(0)==simulation::DockBodyKind::tank?1U:0U)
            |(combat.occupied_body_kind(1)==simulation::DockBodyKind::tank?2U:0U));
        while(SDL_PollEvent(&event)) {
            surface.input.note_event(event);
            arena_touch_event(touch,event,surface.renderer,448,display_height,192);
            if(event.type==SDL_EVENT_QUIT) running=false;
            else if(event.type==SDL_EVENT_GAMEPAD_ADDED) surface.add(event.gdevice.which);
            else if(event.type==SDL_EVENT_GAMEPAD_REMOVED) {
                surface.remove(event.gdevice.which);
            } else if(event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if(event.key.scancode==SDL_SCANCODE_ESCAPE) running=false;
                if(event.key.scancode==SDL_SCANCODE_P) paused=!paused;
                if(event.key.scancode==SDL_SCANCODE_R && live_retry
                    && (combat.state().clear_tick || combat.state().lost)) retry_requested=true;
            } else if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST && !options.hidden) paused=true;
        }
        if(!running) break;
        const auto sampled=surface.input.sample(merge_arena_touch(touch,keyboard_buttons()));
        if(replay.empty() && sampled.pause_pressed) {
            if(live_retry && (combat.state().clear_tick || combat.state().lost)) retry_requested=true;
            else paused=!paused;
        }
        if(retry_requested) {
            combat=simulation::ArenaCombat{combat.state().flight.terrain,combat.state().flight.interior,combat.state().boss_program,{combat.state().flight.pilots[0].ship,combat.state().flight.pilots[1].ship},combat.state().lock_on,combat.state().mechs?combat.state().mechs->sites:std::vector<simulation::DockSite>{},combat.state().mechs?std::optional{combat.state().mechs->spawn}:std::nullopt};clock.reset();paused=false;
            downs={};respawns={};surface.input.discard_pending_actions();previous=started;++retries;
            std::cout<<"arena_retry count="<<retries<<" health=100,100 reserves=2,2 boss=240\n";
        }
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
        double render_alpha=1;
        const auto before_pause=current();
        const auto combat_before_pause=combat.state();
        if(paused || scheduled_pause) {
            ++paused_frames;clock.reset();surface.input.discard_pending_actions();
        } else {
            const auto batch=clock.advance(elapsed);render_alpha=batch.interpolation_alpha;
            for(unsigned step=0;step<batch.simulation_steps;++step) {
                if((options.ticks && current().ticks>=options.ticks)
                    || (recording.is_open() && current().ticks>=100000)) break;
                const auto tick=current().ticks;
                const auto held=replay.empty()?surface.input.consume_tick():replay.at(static_cast<std::size_t>(tick));
                if(recording.is_open()) recording<<tick<<' '<<held[0]<<' '<<held[1]<<'\n';
                const std::array controls{input::all_range_controls(held[0]),input::all_range_controls(held[1])};
                if(options.boss) {
                    const auto before=combat.state().health;
                    const auto aim0=input::arena_aim(held[0]),aim1=input::arena_aim(held[1]);
                    combat.tick(controls,{bool(held[0]&input::b),bool(held[1]&input::b)},trig,false,combat.dock_targets(),
                        {simulation::ArenaTurretControls{aim0[0],aim0[1]},simulation::ArenaTurretControls{aim1[0],aim1[1]}});
                    for(unsigned p=0;p<2;++p) {
                        const bool down=before[p] && !combat.state().health[p];
                        const bool rejoined=!before[p] && combat.state().health[p];
                        if(down || rejoined) {
                            if(down) ++downs[p];else ++respawns[p];
                            const auto capture_index=p*2+(rejoined?1:0);
                            if(!captured[capture_index]) pending_capture[capture_index]=true;
                            std::cout<<"arena_lifecycle tick="<<current().ticks<<" player="<<p+1
                                <<" event="<<(down?"down":"respawn")<<" hp="<<combat.state().health[p]
                                <<" reserves="<<unsigned(combat.state().reserves[p])<<'\n';
                        }
                    }
                }
                else flight.tick(controls,trig);
                presentation.observe(current(),options.boss?&combat.state():nullptr,retries,false,options.boss?&combat.motions():&flight.motions());
            }
        }
        if((paused || scheduled_pause) && (current()!=before_pause || combat.state()!=combat_before_pause))
            throw std::runtime_error("arena pause changed simulation state");
        presentation.observe(current(),options.boss?&combat.state():nullptr,retries,paused || scheduled_pause,
            options.boss?&combat.motions():&flight.motions());
        if(options.ticks && current().ticks>=options.ticks)render_alpha=options.capture_alpha/1000.;
        const auto visual=presentation.sample(render_alpha);
        scene.draw(current(),options.boss?&combat.state():nullptr,trig,split,paused || scheduled_pause,
            live_retry?"R/START TO RETRY":"",[&](const auto& view,auto& target,unsigned pilot) {surface.draw(view,target,pilot,options.gpu);},&visual);
        auto& display=options.touch_players?touch_display:split;
        if(options.touch_players) {
            display.clear(0);std::copy(split.pixels().begin(),split.pixels().end(),display.pixels().begin());
            draw_arena_touch(touch,touch_text,display,192,false,true,
                live_retry && (combat.state().clear_tick || combat.state().lost)?ArenaTouchAction::retry:
                paused || scheduled_pause?ArenaTouchAction::resume:ArenaTouchAction::pause);
        }
        render::expand_rgba(display,rgba);
        check(SDL_UpdateTexture(surface.texture,nullptr,rgba.data(),448*4));
        check(SDL_RenderClear(surface.renderer));check(SDL_RenderTexture(surface.renderer,surface.texture,nullptr,nullptr));
        check(SDL_RenderPresent(surface.renderer));
        for(unsigned index=0;index<4;++index) if(pending_capture[index]) {
            if(!options.lifecycle_captures.empty()) {
                const auto name="p"+std::to_string(index/2+1)+(index%2?"-respawn.bmp":"-down.bmp");
                render::write_bmp(display,options.lifecycle_captures/name);
                std::cout<<"arena_lifecycle_capture file="<<name<<" tick="<<current().ticks<<'\n';
            }
            captured[index]=true;pending_capture[index]=false;
        }
        const bool automatic_retry_pending=options.retry_on_clear && combat.state().clear_tick && !retries;
        if(options.ticks && current().ticks>=options.ticks && !automatic_retry_pending) running=false;
        // Match the replay reader's bounded format instead of writing a file
        // that a later session cannot load.
        if(recording.is_open() && current().ticks>=100000) running=false;
        if(options.ticks && frame>options.ticks*options.fps/20*4*(options.retry_on_clear?2:1)+2000)
            throw std::runtime_error("arena finite run exceeded frame budget");
        if(!options.ticks) {
            const auto duration=SDL_GetTicksNS()-started;
            const auto budget=1000000000ULL/options.fps;
            if(duration<budget) SDL_DelayNS(budget-duration);
        }
    }
    if(recording.is_open()) {recording.flush();if(!recording) throw std::runtime_error("arena recording write failed");}
    if(!options.save.empty()) {
        const simulation::ArenaSavedState state=options.boss?simulation::ArenaSavedState{combat.state()}:simulation::ArenaSavedState{flight.state()};
        const auto saved=simulation::encode_arena_save(state,manifest);
        std::ofstream output(options.save,std::ios::binary);
        if(!output) throw std::runtime_error("cannot create arena save");
        output.write(reinterpret_cast<const char*>(saved.data()),static_cast<std::streamsize>(saved.size()));
        output.flush();if(!output) throw std::runtime_error("arena save write failed");
        std::cout<<"arena_saved tick="<<current().ticks<<" bytes="<<saved.size()<<'\n';
    }
    if(!options.capture.empty()) render::write_bmp(options.touch_players?touch_display:split,options.capture);
    std::cout<<"arena_ticks="<<current().ticks<<" frames="<<frame<<" paused_frames="<<paused_frames
        <<" checksum="<<std::hex<<state_hash(current(),options.boss?&combat.state():nullptr)<<std::dec
        <<" hidden="<<options.hidden<<" renderer="<<SDL_GetRendererName(surface.renderer)<<'\n';
    if(options.ticks && current().ticks!=options.ticks) return 1;
    if(options.boss) std::cout<<"arena_boss_health="<<combat.state().boss_health<<" clear_tick="<<combat.state().clear_tick
        <<" damage1="<<combat.state().damage_dealt[0]<<" damage2="<<combat.state().damage_dealt[1]
        <<" hp1="<<combat.state().health[0]<<" hp2="<<combat.state().health[1]<<'\n';
    if(options.boss) std::cout<<"arena_lifecycle_summary downs="<<downs[0]<<','<<downs[1]
        <<" respawns="<<respawns[0]<<','<<respawns[1]<<" retries="<<retries<<'\n';
    if(options.boss && combat.state().mechs) {
        const auto& saved=*combat.state().mechs;
        simulation::ArenaGroundController mechs{simulation::DockableWorld(saved.sites,current().interior,saved.spawn),current().terrain};mechs.load_state(saved.controller);
        const auto& world=mechs.world();std::cout<<"arena_mechs occupancy="<<world.ownership().cores[0].body<<','<<world.ownership().cores[1].body;
        for(unsigned i=0;i<world.sites().size();++i)std::cout<<" body"<<world.sites()[i].body.id<<'='<<world.ownership().bodies[i].health<<','<<world.body_positions()[i][0]<<','<<world.body_positions()[i][1]<<','<<world.body_positions()[i][2];
        std::cout<<'\n';
    }
    if(options.require_clear && (!combat.state().clear_tick || !combat.state().damage_dealt[0] || !combat.state().damage_dealt[1])) return 1;
    for(unsigned p=0;p<2;++p) if((options.require_respawn&(1U<<p)) && !respawns[p]) return 1;
    if(options.retry_on_clear && retries!=1) return 1;
    return 0;
} catch(const std::exception& error) {
    std::cerr<<"All-range prototype: "<<error.what()<<'\n';return 1;
}
} // namespace starfox::app
