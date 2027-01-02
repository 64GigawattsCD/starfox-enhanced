#pragma once
#include "starfox/input/arena_touch.hpp"
#include "starfox/render/scaled_text_renderer.hpp"
#include <SDL3/SDL.h>
#include <cmath>

namespace starfox::app {
inline unsigned touch_player_option(std::string_view value) {
    if(value=="none")return 0;if(value=="1")return 1;if(value=="2")return 2;if(value=="both")return 3;
    throw std::invalid_argument("Touch player must be none, 1, 2 or both");
}
inline void arena_touch_event(input::ArenaTouch& touch,const SDL_Event& event,SDL_Renderer* renderer=nullptr,int logical_width=0,int logical_height=0,int content_height=0) {
    if(!touch.players())return;
    if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST || event.type==SDL_EVENT_WINDOW_HIDDEN || event.type==SDL_EVENT_WINDOW_RESIZED)touch.reset();
    else if(event.type==SDL_EVENT_FINGER_CANCELED)touch.cancel(event.tfinger.touchID,event.tfinger.fingerID);
    else if(event.type==SDL_EVENT_FINGER_UP)
        touch.up(event.tfinger.touchID,event.tfinger.fingerID);
    else if(event.type==SDL_EVENT_FINGER_DOWN || event.type==SDL_EVENT_FINGER_MOTION) {
        float nx=event.tfinger.x,ny=event.tfinger.y;
        if(renderer && logical_width>0 && logical_height>0) {
            int width{},height{};float x{},y{};
            if(!SDL_GetWindowSize(SDL_GetRenderWindow(renderer),&width,&height)
                || !SDL_RenderCoordinatesFromWindow(renderer,nx*width,ny*height,&x,&y)) {
                touch.cancel(event.tfinger.touchID,event.tfinger.fingerID);return;
            }
            nx=x/logical_width;ny=(y-content_height)/(logical_height-content_height);
        }
        if(!std::isfinite(nx) || !std::isfinite(ny) || nx<0 || nx>1 || ny<0 || ny>1) {
            touch.cancel(event.tfinger.touchID,event.tfinger.fingerID);return;
        }
        const auto x=int(nx*1000),y=int(ny*1000);
        if(event.type==SDL_EVENT_FINGER_DOWN)touch.down(event.tfinger.touchID,event.tfinger.fingerID,x,y);
        else touch.motion(event.tfinger.touchID,event.tfinger.fingerID,x,y);
    }
}
inline std::array<input::ButtonMask,2> merge_arena_touch(input::ArenaTouch& touch,std::array<input::ButtonMask,2> buttons) {
    const auto sampled=touch.sample();for(unsigned p=0;p<2;++p)buttons[p]|=sampled[p];return buttons;
}
enum class ArenaTouchAction {pause,resume,retry,exit};
inline void draw_arena_touch(const input::ArenaTouch& touch,const render::ScaledTextRenderer& text,render::Framebuffer& frame,int content_height,bool strategic=false,bool crew=true,ArenaTouchAction action=ArenaTouchAction::pause) {
    const auto held=touch.held();const int width=frame.width(),height=int(frame.height())-content_height;
    if(!touch.players())return;
    for(int x=0;x<width;++x)frame.set(x,content_height,14);
    for(unsigned p=0;p<2;++p)if(touch.players()&(1U<<p))for(unsigned index=0;index<input::arena_touch_regions.size();++index) {
        if((action==ArenaTouchAction::retry || action==ArenaTouchAction::exit) && index!=6)continue;
        if(strategic && (index==1 || index==2 || index==4 || (index==5 && !crew)))continue;
        const auto& region=input::arena_touch_regions[index];
        const int left=(int(p)*1000+region.left)*width/2000,right=(int(p)*1000+region.right)*width/2000;
        const int top=content_height+region.top*height/1000,bottom=content_height+region.bottom*height/1000;
        const std::uint8_t ink=(held[p]&(index?region.button:input::left|input::right|input::up|input::down))?10:14;
        for(int x=left;x<right;++x){frame.set(x,top,ink);frame.set(x,bottom-1,ink);}
        for(int y=top;y<bottom;++y){frame.set(left,y,ink);frame.set(right-1,y,ink);}
        if(index==0) {
            const int w=(right-left)/3,h=(bottom-top)/3;
            text.draw_ascii("L",left+w/2-3,top+h+h/2-4,frame,ink,0);
            text.draw_ascii("R",right-w/2-3,top+h+h/2-4,frame,ink,0);
            if(!strategic){text.draw_ascii("U",left+w+w/2-3,top+h/2-4,frame,ink,0);text.draw_ascii("D",left+w+w/2-3,bottom-h/2-4,frame,ink,0);}
        } else {
            const auto label=index==6?(action==ArenaTouchAction::resume?"RESUME":action==ArenaTouchAction::retry?"RETRY":action==ArenaTouchAction::exit?"EXIT":"PAUSE"):
                !strategic && index==3 && touch.tank_aim(p)?"AIM/FIRE":strategic && index==5?"SWAP":strategic && index==3?"GO":region.label;
            text.draw_ascii(label,left+2,(top+bottom)/2-4,frame,ink,0);
        }
    }
}
}
