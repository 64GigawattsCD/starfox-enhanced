#include "starfox/app/campaign_library_ui.hpp"
#include "starfox/app/campaign_pointer.hpp"
#include "starfox/app/campaign_import_io.hpp"
#include "starfox/localization/bitmap_font.hpp"
#include "starfox/render/framebuffer.hpp"
#include "starfox/render/palette.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <cstdlib>
#include <sstream>
#include <memory>
#include <atomic>

namespace starfox::app {
namespace {
struct CampaignDialog {std::atomic<bool> complete{};std::string source,error;};
void campaign_dialog_callback(void* userdata,const char* const* files,int) {
    std::unique_ptr<std::shared_ptr<CampaignDialog>> owner{static_cast<std::shared_ptr<CampaignDialog>*>(userdata)};
    auto& state=**owner;
    if(!files)state.error=SDL_GetError();else if(files[0])state.source=files[0];
    state.complete.store(true,std::memory_order_release);
}
}
std::optional<CampaignLaunch> show_campaign_library(CampaignCatalog catalog,const std::filesystem::path& folder,bool reopening) {
    const auto data_root=catalog.data_root;
    const auto sf2_entry=std::find_if(catalog.entries.begin(),catalog.entries.end(),[](const auto& e){return e.sf2;});
    const bool sf2_enabled=sf2_entry!=catalog.entries.end();
    const auto sf2_rom=sf2_enabled?sf2_entry->file:std::filesystem::path{};
    CampaignMenu menu{std::move(catalog)};
    const bool testing=std::getenv("STARFOX_TEST_FRAMES")!=nullptr;
    const bool hidden=testing && std::getenv("STARFOX_TEST_HIDDEN");
    struct Surface {
        SDL_Window* window{};SDL_Renderer* renderer{};SDL_Texture* texture{};SDL_Gamepad* pad{};
        ~Surface(){if(pad) SDL_CloseGamepad(pad);SDL_DestroyTexture(texture);SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);}
    } ui;
    const auto check=[](bool okay){if(!okay) throw std::runtime_error(std::string("Campaign library: ")+SDL_GetError());};
    ui.window=SDL_CreateWindow("Star Fox Enhanced - Campaigns",640,480,SDL_WINDOW_RESIZABLE|(hidden?SDL_WINDOW_HIDDEN:0));check(ui.window!=nullptr);
    ui.renderer=SDL_CreateRenderer(ui.window,"software");check(ui.renderer!=nullptr);
    check(SDL_SetRenderLogicalPresentation(ui.renderer,640,480,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    ui.texture=SDL_CreateTexture(ui.renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,640,480);check(ui.texture!=nullptr);
    check(SDL_SetTextureScaleMode(ui.texture,SDL_SCALEMODE_NEAREST));
    int controllers{};auto* ids=SDL_GetGamepads(&controllers);
    for(int i=0;i<controllers && !ui.pad;++i) ui.pad=SDL_OpenGamepad(ids[i]);
    SDL_free(ids);
    render::Framebuffer frame{320,240,2};
    const std::array<render::Rgba8,8> palette{{{8,16,30,255},{24,42,66,255},{38,90,130,255},{240,246,255,255},
        {142,166,190,255},{255,205,84,255},{245,123,123,255},{50,180,145,255}}};
    std::vector<std::uint8_t> rgba(640*480*4);
    const auto rectangle=[&](int x,int y,int w,int h,std::uint8_t ink) {
        for(int row=y;row<y+h;++row) for(int column=x;column<x+w;++column) frame.set(column,row,ink);
    };
    const auto text=[&](const std::string& value,int x,int y,std::uint8_t ink,int max_lines=1,unsigned edge=8) {
        const char* cursor=value.c_str();
        const int left=x;int line=0;
        for(auto code=SDL_StepUTF8(&cursor,nullptr);code;code=SDL_StepUTF8(&cursor,nullptr)) {
            // Full-width Latin forms keep the small bitmap UI readable.
            const auto display=code>=33 && code<=126?code+0xfee0:code;
            const auto* glyph=localization::glyph(display);if(!glyph) glyph=localization::glyph(U'?');
            if(!glyph) continue;
            const int advance=int(glyph->advance*edge/8);
            if(code=='\n' || x+advance>308) {x=left;y+=int(edge)+3;if(++line>=max_lines) break;if(code=='\n') continue;}
            if(code>=32) {frame.glyph8(x,y,glyph->rows,ink,edge);x+=advance;}
        }
    };
    struct Script {unsigned frame;SDL_Scancode key;int x{},y{};bool tap{};};std::vector<Script> script;
    if(const auto* raw=testing?std::getenv(reopening?"STARFOX_TEST_CAMPAIGN_REOPEN_ACTIONS":"STARFOX_TEST_CAMPAIGN_ACTIONS"):nullptr) {
        std::istringstream input{raw};std::string item;
        while(std::getline(input,item,',')) {
            const auto separator=item.find(':');if(separator==std::string::npos) throw std::runtime_error("Campaign actions require frame:key");
            const auto time=item.substr(0,separator),key=item.substr(separator+1);
            if(time.empty() || !std::all_of(time.begin(),time.end(),[](char c){return c>='0'&&c<='9';})) throw std::runtime_error("Invalid campaign action frame");
            const auto number=std::stoul(time);if(number>600 || script.size()>=128) throw std::runtime_error("Campaign action limit exceeded");
            if(key.starts_with("tap@")) {
                const auto split=key.find('@',4);if(split==std::string::npos)throw std::runtime_error("Campaign tap requires tap@x@y");
                const auto coordinate=[](const std::string& value){std::size_t used{};const int n=std::stoi(value,&used);if(used!=value.size() || n< -320 || n>640)throw std::runtime_error("Invalid campaign tap coordinate");return n;};
                script.push_back({static_cast<unsigned>(number),SDL_SCANCODE_UNKNOWN,coordinate(key.substr(4,split-4)),coordinate(key.substr(split+1)),true});continue;
            }
            const auto code=key=="up"?SDL_SCANCODE_UP:key=="down"?SDL_SCANCODE_DOWN:key=="left"?SDL_SCANCODE_LEFT:
                key=="right"?SDL_SCANCODE_RIGHT:key=="enter"?SDL_SCANCODE_RETURN:key=="escape"?SDL_SCANCODE_ESCAPE:key=="import"?SDL_SCANCODE_I:SDL_SCANCODE_UNKNOWN;
            if(code==SDL_SCANCODE_UNKNOWN) throw std::runtime_error("Unknown campaign action key");
            script.push_back({static_cast<unsigned>(number),code});
        }
    }
    std::optional<unsigned> capture_tick;
    if(const auto* value=testing?std::getenv("STARFOX_TEST_CAMPAIGN_CAPTURE_FRAME"):nullptr) {
        std::size_t used{};const std::string raw{value};const auto n=std::stoul(raw,&used);
        if(used!=raw.size() || n>600)throw std::runtime_error("Invalid campaign capture frame");
        capture_tick=static_cast<unsigned>(n);
    }
    std::optional<CampaignLaunch> launch;
    CampaignTouch touch;
    std::shared_ptr<CampaignDialog> pending_import;std::string import_message;
    const auto act=[&](CampaignAction action){if(!launch && !menu.cancelled()) launch=menu.input(action);};
    for(unsigned tick=0;;++tick) {
        if(testing && tick>600) throw std::runtime_error("Campaign menu test did not choose an action");
        for(const auto& action:script) if(action.frame==tick) {
            SDL_Event event{};
            if(action.tap) {
                float x{},y{};int width{},height{};
                check(SDL_RenderCoordinatesToWindow(ui.renderer,action.x*2,action.y*2,&x,&y));check(SDL_GetWindowSize(ui.window,&width,&height));
                event.type=SDL_EVENT_FINGER_DOWN;event.tfinger.touchID=7;event.tfinger.fingerID=1;event.tfinger.x=x/width;event.tfinger.y=y/height;SDL_PushEvent(&event);
                event.type=SDL_EVENT_FINGER_UP;SDL_PushEvent(&event);
                // SDL may also emit this compatibility event. It must not turn
                // opening details into an unintended new-game/setting action.
                event={};event.type=SDL_EVENT_MOUSE_BUTTON_DOWN;event.button.which=SDL_TOUCH_MOUSEID;event.button.button=SDL_BUTTON_LEFT;event.button.clicks=2;event.button.x=x;event.button.y=y;SDL_PushEvent(&event);
            } else {event.type=SDL_EVENT_KEY_DOWN;event.key.down=true;event.key.scancode=action.key;SDL_PushEvent(&event);}
        }
        SDL_Event event;
        while(SDL_PollEvent(&event)) {
            if(event.type==SDL_EVENT_QUIT) {while(menu.details()) act(CampaignAction::back);act(CampaignAction::back);}
            else if(event.type==SDL_EVENT_GAMEPAD_ADDED && !ui.pad) ui.pad=SDL_OpenGamepad(event.gdevice.which);
            else if(event.type==SDL_EVENT_GAMEPAD_REMOVED && ui.pad && SDL_GetGamepadID(ui.pad)==event.gdevice.which) {
                SDL_CloseGamepad(ui.pad);ui.pad=nullptr;int count{};auto* connected=SDL_GetGamepads(&count);
                for(int i=0;i<count && !ui.pad;++i) if(connected[i]!=event.gdevice.which) ui.pad=SDL_OpenGamepad(connected[i]);
                SDL_free(connected);
            }
            else if(event.type==SDL_EVENT_KEY_DOWN) {
                switch(event.key.scancode) {
                case SDL_SCANCODE_UP:act(CampaignAction::up);break;
                case SDL_SCANCODE_DOWN:act(CampaignAction::down);break;
                case SDL_SCANCODE_LEFT:act(CampaignAction::left);break;
                case SDL_SCANCODE_RIGHT:act(CampaignAction::right);break;
                case SDL_SCANCODE_RETURN:case SDL_SCANCODE_KP_ENTER:case SDL_SCANCODE_SPACE:if(!event.key.repeat) act(CampaignAction::accept);break;
                case SDL_SCANCODE_ESCAPE:if(!event.key.repeat) act(CampaignAction::back);break;
                case SDL_SCANCODE_I:if(!event.key.repeat)act(CampaignAction::import_pack);break;
                default:break;
                }
            } else if(event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN && ui.pad && event.gbutton.which==SDL_GetGamepadID(ui.pad)) {
                switch(event.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_DPAD_UP:act(CampaignAction::up);break;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN:act(CampaignAction::down);break;
                case SDL_GAMEPAD_BUTTON_DPAD_LEFT:act(CampaignAction::left);break;
                case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:act(CampaignAction::right);break;
                case SDL_GAMEPAD_BUTTON_SOUTH:act(CampaignAction::accept);break;
                case SDL_GAMEPAD_BUTTON_EAST:act(CampaignAction::back);break;
                case SDL_GAMEPAD_BUTTON_NORTH:act(CampaignAction::import_pack);break;
                default:break;
                }
            } else if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST || event.type==SDL_EVENT_WINDOW_RESIZED || event.type==SDL_EVENT_WINDOW_HIDDEN)touch.reset();
            else if(event.type==SDL_EVENT_FINGER_CANCELED)touch.cancel(event.tfinger.touchID,event.tfinger.fingerID);
            else if((event.type==SDL_EVENT_FINGER_DOWN || event.type==SDL_EVENT_FINGER_UP) && event.tfinger.touchID!=SDL_MOUSE_TOUCHID) {
                int width{},height{};float x{},y{};
                if(SDL_GetWindowSize(ui.window,&width,&height) && SDL_RenderCoordinatesFromWindow(ui.renderer,event.tfinger.x*width,event.tfinger.y*height,&x,&y)) {
                    if(event.type==SDL_EVENT_FINGER_DOWN)touch.down(menu,event.tfinger.touchID,event.tfinger.fingerID,x/2,y/2);
                    else launch=touch.up(menu,event.tfinger.touchID,event.tfinger.fingerID,x/2,y/2);
                } else touch.reset();
            } else if(event.type==SDL_EVENT_MOUSE_WHEEL && event.wheel.y!=0) act(event.wheel.y>0?CampaignAction::up:CampaignAction::down);
            else if(event.type==SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button==SDL_BUTTON_LEFT && event.button.which!=SDL_TOUCH_MOUSEID) {
                float x{},y{};if(SDL_RenderCoordinatesFromWindow(ui.renderer,event.button.x,event.button.y,&x,&y)) {
                    launch=campaign_activate(menu,campaign_hit(menu,x/2,y/2),event.button.clicks>=2);
                }
            }
            if(launch || menu.cancelled()) break;
        }
        if(!launch && !menu.cancelled() && menu.take_import_request() && !pending_import) {
            pending_import=std::make_shared<CampaignDialog>();import_message="Choose a campaign pack";
            if(const auto* source=testing?std::getenv("STARFOX_TEST_CAMPAIGN_IMPORT"):nullptr) {
                pending_import->source=source;pending_import->complete.store(true,std::memory_order_release);
            } else {
                // Android uses MIME types, so these custom binary formats need
                // an unrestricted document picker. Content is validated below.
                SDL_ShowOpenFileDialog(campaign_dialog_callback,new std::shared_ptr<CampaignDialog>{pending_import},ui.window,nullptr,0,nullptr,false);
            }
        }
        if(pending_import && pending_import->complete.load(std::memory_order_acquire) && !launch && !menu.cancelled()) {
            try {
                if(!pending_import->error.empty())throw std::runtime_error(pending_import->error);
                if(!pending_import->source.empty()) {
                    const auto installed=import_campaign(pending_import->source,folder,data_root);
                    menu=CampaignMenu{scan_campaigns(folder,data_root,sf2_enabled,sf2_rom)};touch.reset();
                    for(std::size_t i=0;i<menu.catalog().entries.size();++i)if((menu.catalog().entries[i].file==installed.destination || menu.catalog().entries[i].speech_cache==installed.destination)){menu.select(i);break;}
                    import_message=installed.already_installed?"This file is already installed":installed.speech?"Speech imported. Enable it in campaign details.":"Campaign imported. Select it to play.";
                } else import_message.clear();
            } catch(const std::exception& error){import_message=error.what();}
            pending_import.reset();
        }
        frame.clear(0);rectangle(0,0,320,24,1);text("STAR FOX ENHANCED",12,6,5,1,12);
        if(menu.briefing()) {
            const auto& page=menu.briefing_pages().at(menu.briefing_page());
            text("MISSION BRIEFING",12,32,5);text(page.mission,12,49,4,2);
            for(std::size_t i=0;i<page.lines.size();++i)text(page.lines[i],12,79+int(i)*11,3);
            text("PAGE "+std::to_string(menu.briefing_page()+1)+" / "+std::to_string(menu.briefing_pages().size()),12,204,4);
        } else if(!menu.details()) {
            text("CAMPAIGNS",12,32,3);text(std::to_string(menu.selected()+1)+" / "+std::to_string(menu.catalog().entries.size()),116,32,4);
            text("IMPORT I",216,32,pending_import?4:3);
            const auto start=(menu.selected()/8)*8;
            for(std::size_t i=start;i<menu.catalog().entries.size() && i<start+8;++i) {
                const auto y=48+int(i-start)*16;const auto& entry=menu.catalog().entries[i];
                if(i==menu.selected()) rectangle(8,y,304,14,2);
                text((i==menu.selected()?"> ":"  ")+entry.title,12,y+3,entry.error.empty()?3:6);
            }
            if(!import_message.empty())text(import_message,12,184,4,3);
            else {const auto native=folder.u8string();text("Pack folder: "+std::string(native.begin(),native.end()),12,184,4,2);text(menu.catalog().notice,12,208,6,1);}
        } else {
            const auto& entry=menu.entry();text(entry.title,12,32,5,2,8);
            text(std::string(entry.sf2?"VANILLA SF2":entry.interception?"INTERCEPTION":entry.ex?"STAR FOX EX":"ORIGINAL")+"  |  "+(entry.players==3?"1 OR 2 PLAYERS":entry.players==2?"2 PLAYERS":"1 PLAYER"),12,65,4);
            if(entry.pack) text(entry.pack->id+"  REV "+std::to_string(entry.pack->revision),12,80,4);
            std::vector<std::string> labels{"NEW GAME",entry.checkpoint?"CONTINUE":"CONTINUE - NO CHECKPOINT","NEW GAME PLAYERS: "+std::to_string(menu.players())};
            if(menu.speech_available()) {
                labels.push_back(std::string("RADIO VOICE: ")+(menu.cached_speech()?"CACHED":"ORIGINAL"));
                labels.push_back("< SPEECH VOLUME: "+std::to_string(menu.speech_volume())+"% >");
            }
            if(entry.sf2)labels={"PLAY"};
            if(entry.interception) {
                constexpr std::array names{"NONE","P1","P2","BOTH"};
                labels.push_back(std::string("TOUCH PILOTS: ")+names[menu.touch_players()]);
            }
            if(menu.briefing_available())labels.push_back("MISSION BRIEFINGS");
            labels.push_back("BACK");
            const auto spacing=menu.action_spacing();
            for(unsigned i=0;i<labels.size();++i) {
                if(menu.action()==i) rectangle(8,100+int(i)*spacing,304,14,2);
                text((menu.action()==i?"> ":"  ")+labels[i],12,103+int(i)*spacing,
                    (i<3 && !entry.error.empty()) || (i==1 && !entry.sf2 && !entry.checkpoint)?4:3);
            }
            const auto message=!menu.message().empty()?menu.message():!entry.error.empty()?entry.error:
                entry.sf2?"Original SF2 with separate battery data. Escape returns to this library.":
                entry.interception?"Shared fleet, two pilots. Autosaves during play and on exit. Continue starts paused.":
                entry.checkpoint?"Continue keeps saved players. New game replaces the checkpoint after your next clear.":
                "Separate settings and progress. Checkpoints appear after a mission clear.";
            text(message,12,menu.action_count()>4?190:178,entry.error.empty()?4:6,menu.action_count()>4?2:3);
        }
        rectangle(0,224,320,16,1);
        if(menu.briefing()) {text("< PAGE",12,228,menu.briefing_page()?3:4);text("PAGE >",116,228,menu.briefing_page()+1<menu.briefing_pages().size()?3:4);}
        else if(!menu.details()) {text("< PAGE",12,228,menu.selected()>=8?3:4);text("PAGE >",116,228,(menu.selected()/8+1)*8<menu.catalog().entries.size()?3:4);}
        text("BACK",228,228,3);
        const auto pixels=frame.pixels();for(std::size_t i=0;i<pixels.size();++i) {const auto colour=palette[pixels[i]];rgba[i*4]=colour.r;rgba[i*4+1]=colour.g;rgba[i*4+2]=colour.b;rgba[i*4+3]=255;}
        check(SDL_UpdateTexture(ui.texture,nullptr,rgba.data(),640*4));check(SDL_RenderClear(ui.renderer));check(SDL_RenderTexture(ui.renderer,ui.texture,nullptr,nullptr));check(SDL_RenderPresent(ui.renderer));
        if(testing && (capture_tick?tick==*capture_tick:bool(launch) || menu.cancelled())) if(const auto* capture=std::getenv("STARFOX_TEST_CAMPAIGN_CAPTURE_PATH"))
            render::write_bmp(frame,std::filesystem::u8path(capture),palette);
        if(launch || menu.cancelled()) return launch;
        if(!testing || !std::getenv("STARFOX_TEST_UNPACED")) SDL_Delay(16);
    }
}
} // namespace starfox::app
