#include "starfox/app/sf2_desktop.hpp"
#include "starfox/sf2/session.h"
#include "starfox/state/files.hpp"
#include "starfox/assets/bps.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <vector>
namespace starfox::app {
namespace {
std::vector<std::uint8_t> read(const std::filesystem::path& path,std::size_t size) {
    if(std::filesystem::file_size(path)!=size)throw std::runtime_error("SF2 input has the wrong size: "+path.string());
    std::ifstream file(path,std::ios::binary);if(!file)throw std::runtime_error("Cannot read SF2 input");
    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};
    if(bytes.size()!=size)throw std::runtime_error("Incomplete SF2 input");return bytes;
}
unsigned number(const char* text,unsigned maximum) {
    unsigned n{};if(!text)return 0;const std::string_view value{text};
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),n);
    if(parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size() || !n || n>maximum)throw std::runtime_error("Invalid bounded SF2 test duration");return n;
}
struct Surface {
    SDL_Window* window{};SDL_Renderer* renderer{};SDL_Texture* texture{};
    SDL_AudioStream* audio{};SDL_Gamepad* pad{};bool session{};
    ~Surface(){SDL_DestroyAudioStream(audio);if(pad)SDL_CloseGamepad(pad);SDL_DestroyTexture(texture);SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);if(session)starfox_sf2_close();}
};
std::uint16_t controls(SDL_Gamepad* pad) {
    const auto* key=SDL_GetKeyboardState(nullptr);std::uint16_t bits{};
    constexpr std::array<SDL_Scancode,12> keys{SDL_SCANCODE_Z,SDL_SCANCODE_A,SDL_SCANCODE_RSHIFT,SDL_SCANCODE_RETURN,SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_LEFT,SDL_SCANCODE_RIGHT,SDL_SCANCODE_X,SDL_SCANCODE_S,SDL_SCANCODE_Q,SDL_SCANCODE_W};
    constexpr std::array<SDL_GamepadButton,12> buttons{SDL_GAMEPAD_BUTTON_SOUTH,SDL_GAMEPAD_BUTTON_WEST,SDL_GAMEPAD_BUTTON_BACK,SDL_GAMEPAD_BUTTON_START,SDL_GAMEPAD_BUTTON_DPAD_UP,SDL_GAMEPAD_BUTTON_DPAD_DOWN,SDL_GAMEPAD_BUTTON_DPAD_LEFT,SDL_GAMEPAD_BUTTON_DPAD_RIGHT,SDL_GAMEPAD_BUTTON_EAST,SDL_GAMEPAD_BUTTON_NORTH,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER};
    for(unsigned i=0;i<12;i++)if(key[keys[i]] || (pad && SDL_GetGamepadButton(pad,buttons[i])))bits|=std::uint16_t(0x8000u>>i);
    if(pad){const auto x=SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTX),y=SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTY);if(x<-8000)bits|=0x200;if(x>8000)bits|=0x100;if(y<-8000)bits|=0x800;if(y>8000)bits|=0x400;}
    return bits;
}
}
std::filesystem::path configured_sf2_rom(const std::filesystem::path& root) {
    if(const char* path=std::getenv("STARFOX_SF2_ROM");path && *path)return std::filesystem::u8path(path);
    const auto config=root/"campaigns"/"builtin-sf2"/"rom-path.txt";
    std::error_code ec;if(!std::filesystem::is_regular_file(config,ec) || std::filesystem::file_size(config,ec)>4096)return {};
    std::ifstream file(config,std::ios::binary);std::string path;std::getline(file,path);
    if(!path.empty() && path.back()=='\r')path.pop_back();return std::filesystem::u8path(path);
}
bool run_sf2_desktop(const std::filesystem::path& game,const std::filesystem::path& data) {
    const auto rom=read(game,1048576);std::vector<std::uint8_t> battery;
    const auto battery_file=data/"battery.srm";
    if(std::filesystem::exists(battery_file))battery=read(battery_file,SF2_BATTERY_SIZE);
    Surface ui;
    if(starfox_sf2_open(rom.data(),rom.size(),battery.data(),battery.size())!=SF2_OK)throw std::runtime_error("SF2 requires the supported SNES Classic ROM and a valid battery save");ui.session=true;
    const bool testing=std::getenv("STARFOX_TEST_FRAMES")!=nullptr;
    const bool hidden=testing && std::getenv("STARFOX_TEST_HIDDEN");
    const unsigned limit=testing?number(std::getenv("STARFOX_TEST_SF2_FRAMES"),12000):0;
    const bool unpaced=testing && std::getenv("STARFOX_TEST_UNPACED");
    const auto check=[](bool ok){if(!ok)throw std::runtime_error(std::string("SF2 host: ")+SDL_GetError());};
    ui.window=SDL_CreateWindow("Star Fox 2 - Vanilla | Escape: campaigns",640,480,SDL_WINDOW_RESIZABLE|(hidden?SDL_WINDOW_HIDDEN:0));check(ui.window!=nullptr);
    ui.renderer=SDL_CreateRenderer(ui.window,"software");check(ui.renderer!=nullptr);
    check(SDL_SetRenderLogicalPresentation(ui.renderer,320,240,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    ui.texture=SDL_CreateTexture(ui.renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,256,239);check(ui.texture!=nullptr);check(SDL_SetTextureScaleMode(ui.texture,SDL_SCALEMODE_NEAREST));
    const SDL_AudioSpec spec{SDL_AUDIO_S16,2,SF2_AUDIO_RATE};
    ui.audio=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr);check(ui.audio!=nullptr);check(SDL_ResumeAudioStreamDevice(ui.audio));
    int count{};auto* ids=SDL_GetGamepads(&count);if(count)ui.pad=SDL_OpenGamepad(ids[0]);SDL_free(ids);
    std::vector<std::pair<unsigned,std::uint16_t>> script;
    if(const auto* path=testing?std::getenv("STARFOX_TEST_SF2_INPUT"):nullptr) {
        if(std::filesystem::file_size(path)>32768)throw std::runtime_error("SF2 test script too large");
        std::ifstream input(path);std::string line;
        while(std::getline(input,line)) {
            if(line.empty() || line[0]=='#')continue;
            std::istringstream row(line);unsigned frame,mask;std::string extra;
            if(!(row>>frame>>std::hex>>mask) || row>>extra || mask>65535 || !limit || frame>=limit || (!script.empty() && frame<=script.back().first) || script.size()>=1024)throw std::runtime_error("Invalid SF2 test input");
            script.emplace_back(frame,static_cast<std::uint16_t>(mask));
        }
    }
    bool running=true,back=true,paused=false;unsigned frames{};std::uint64_t audio_frames{};
    std::uint64_t next=SDL_GetTicksNS(),fraction{};StarfoxSf2Video video{};
    while(running) {
        SDL_Event event;
        while(SDL_PollEvent(&event)) {
            if(event.type==SDL_EVENT_QUIT || event.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED){running=false;back=false;}
            if(event.type==SDL_EVENT_KEY_DOWN && event.key.scancode==SDL_SCANCODE_ESCAPE)running=false;
            if(event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button==SDL_GAMEPAD_BUTTON_GUIDE)running=false;
            if(!hidden && event.type==SDL_EVENT_WINDOW_FOCUS_LOST){paused=true;SDL_ClearAudioStream(ui.audio);}
            if(event.type==SDL_EVENT_WINDOW_FOCUS_GAINED){paused=false;next=SDL_GetTicksNS();}
            if(event.type==SDL_EVENT_GAMEPAD_REMOVED && ui.pad && SDL_GetGamepadID(ui.pad)==event.gdevice.which){SDL_CloseGamepad(ui.pad);ui.pad=nullptr;}
            if(event.type==SDL_EVENT_GAMEPAD_ADDED && !ui.pad)ui.pad=SDL_OpenGamepad(event.gdevice.which);
        }
        if(!running)break;
        if(paused){SDL_Delay(8);continue;}
        const auto now=SDL_GetTicksNS();if(!unpaced && now<next){SDL_DelayNS(next-now);continue;}
        std::uint16_t held=testing?0:controls(ui.pad);
        if(!script.empty()){held=0;for(const auto& [at,mask]:script){if(at>frames)break;held=mask;}}
        if(starfox_sf2_step(held,0)!=SF2_OK || starfox_sf2_video(&video)!=SF2_OK)throw std::runtime_error("SF2 session failed");
        std::array<std::int16_t,8192> pcm;const auto samples=starfox_sf2_audio(pcm.data(),pcm.size()/2);audio_frames+=samples;
        // Test fast-forward drains emulated audio but does not queue unbounded output.
        if(!unpaced && samples)check(SDL_PutAudioStreamData(ui.audio,pcm.data(),static_cast<int>(samples*4)));
        const SDL_Rect update{0,0,256,static_cast<int>(video.height)};check(SDL_UpdateTexture(ui.texture,&update,video.argb,1024));check(SDL_SetRenderDrawColor(ui.renderer,0,0,0,255));check(SDL_RenderClear(ui.renderer));
        const SDL_FRect source{0,0,256.f,static_cast<float>(video.height)},target{0,0,320,240};
        check(SDL_RenderTexture(ui.renderer,ui.texture,&source,&target));check(SDL_RenderPresent(ui.renderer));
        ++frames;
        if(limit && frames==limit){
            if(const auto* path=std::getenv("STARFOX_TEST_SF2_CAPTURE")){auto* surface=SDL_RenderReadPixels(ui.renderer,nullptr);check(surface!=nullptr);const bool saved=SDL_SaveBMP(surface,path);SDL_DestroySurface(surface);check(saved);}
            break;
        }
        fraction+=std::uint64_t(SF2_FRAME_CYCLES)*1000000000ull;next+=fraction/SF2_MASTER_RATE;fraction%=SF2_MASTER_RATE;
        if(!unpaced && now>next+250000000ull){next=now;SDL_ClearAudioStream(ui.audio);}
    }
    battery.resize(SF2_BATTERY_SIZE);if(starfox_sf2_battery(battery.data(),battery.size())!=SF2_OK)throw std::runtime_error("SF2 battery export failed");
    std::filesystem::create_directories(data);state::write_atomic(battery_file,battery);
    if(video.argb)std::cerr<<"sf2-host frames="<<frames<<" clock="<<video.master_clock<<" video="<<std::hex<<assets::crc32(std::span(reinterpret_cast<const std::uint8_t*>(video.argb),video.width*video.height*4))<<" battery="<<assets::crc32(battery)<<std::dec<<" audio_frames="<<audio_frames<<" return_library="<<back<<'\n';
    return back;
}
}
