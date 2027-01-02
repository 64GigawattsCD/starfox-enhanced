#pragma once
#include "starfox/input/buttons.hpp"
#include "starfox/input/arena_aim.hpp"
#include <array>
#include <cstdint>
#include <string_view>
#include <stdexcept>

namespace starfox::input {
struct ArenaTouchRegion {
    int left,top,right,bottom;ButtonMask button;std::string_view label;
    bool contains(int x,int y) const noexcept {return x>=left && x<right && y>=top && y<bottom;}
};
// Coordinates are thousandths of each pilot's horizontal half of the footer.
inline constexpr std::array<ArenaTouchRegion,7> arena_touch_regions{{
    {30,80,380,950,0,"MOVE"},{450,670,660,950,x,"BOOST"},
    {450,370,660,620,y,"BRAKE"},{700,670,970,950,b,"FIRE"},
    {700,370,970,620,right_shoulder,"LOCK"},{450,80,660,330,a,"MODE"},
    {700,80,970,330,start,"PAUSE"}}};

class ArenaTouch {
public:
    explicit ArenaTouch(unsigned players=0):players_(players) {
        if(players>3)throw std::invalid_argument("Invalid touch player mask");
    }
    unsigned players() const noexcept {return players_;}
    bool tank_aim(unsigned player) const noexcept {return player<2 && (tanks_&(1U<<player));}
    void set_tank_aim(unsigned mask) noexcept {
        mask&=players_;
        for(unsigned p=0;p<2;++p)if((mask^tanks_)&(1U<<p)) {
            for(auto& finger:fingers_)if(finger.active && finger.player==p)finger={};
            pending_[p]=0;
        }
        tanks_=mask;
    }
    void reset() noexcept {fingers_={};pending_={};}
    void down(std::int64_t device,std::int64_t id,int x,int y) noexcept {
        // Ownership is captured on DOWN; moving across the seam cannot steal P2.
        if(x<0 || x>=1000 || y<0 || y>=1000)return;
        for(const auto& finger:fingers_)if(finger.active && finger.device==device && finger.id==id)return;
        const unsigned player=x>=500; if(!(players_&(1U<<player)))return;
        const int local=x*2-int(player)*1000;
        for(unsigned region=0;region<arena_touch_regions.size();++region)if(arena_touch_regions[region].contains(local,y)) {
            for(auto& finger:fingers_)if(!finger.active) {
                finger={true,device,id,player,region,0,local,y};update(finger,local,y);return;
            }
            return;
        }
    }
    void motion(std::int64_t device,std::int64_t id,int x,int y) noexcept {
        for(auto& finger:fingers_)if(finger.active && finger.device==device && finger.id==id)
            update(finger,x<0 || x>=1000?-1:x*2-int(finger.player)*1000,y);
    }
    void up(std::int64_t device,std::int64_t id) noexcept {
        for(auto& finger:fingers_)if(finger.active && finger.device==device && finger.id==id)finger={};
    }
    void cancel(std::int64_t device,std::int64_t id) noexcept {
        for(auto& finger:fingers_)if(finger.active && finger.device==device && finger.id==id) {
            pending_[finger.player]&=~arena_touch_regions[finger.region].button;finger={};
        }
    }
    std::array<ButtonMask,2> held() const noexcept {
        std::array<ButtonMask,2> result{};
        for(const auto& finger:fingers_)if(finger.active)result[finger.player]|=finger.mask;
        return result;
    }
    std::array<ButtonMask,2> sample() noexcept {
        auto result=held();for(unsigned p=0;p<2;++p)result[p]|=pending_[p];pending_={};return result;
    }
private:
    struct Finger {bool active{};std::int64_t device{},id{};unsigned player{},region{};ButtonMask mask{};int anchor_x{},anchor_y{};};
    unsigned players_{},tanks_{};std::array<Finger,10> fingers_{};std::array<ButtonMask,2> pending_{};
    void update(Finger& finger,int x,int y) noexcept {
        const auto& region=arena_touch_regions[finger.region];ButtonMask next{};
        if(finger.region==3 && tank_aim(finger.player) && x>=0 && x<1000 && y>=0 && y<1000) {
            next=b|drag_aim(float(x-finger.anchor_x),float(y-finger.anchor_y),60);
        } else if(region.contains(x,y)) {
            next=region.button;
            if(finger.region==0) {
                const auto column=(x-region.left)*3/(region.right-region.left);
                const auto row=(y-region.top)*3/(region.bottom-region.top);
                if(column==0)next|=left;if(column==2)next|=right;
                if(row==0)next|=input::up;if(row==2)next|=input::down;
            }
        }
        pending_[finger.player]|=(next&~finger.mask)&(b|a|start);
        finger.mask=next;
    }
};
}
