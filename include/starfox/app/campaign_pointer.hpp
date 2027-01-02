#pragma once
#include "starfox/app/campaign_library.hpp"
#include <cmath>

namespace starfox::app {
enum class CampaignHitKind {none,row,action,back,previous,next,import_pack};
struct CampaignHit {
    CampaignHitKind kind{};std::size_t index{},entry{};bool decrease{};
    bool operator==(const CampaignHit&) const=default;
};
inline CampaignHit campaign_hit(const CampaignMenu& menu,float x,float y) {
    if(!std::isfinite(x) || !std::isfinite(y) || x<8 || x>=312 || y<0 || y>=240)return {};
    if(!menu.details() && y>=28 && y<44 && x>=216)return {CampaignHitKind::import_pack};
    if(y>=224) {
        if(x>=216)return {CampaignHitKind::back,0,menu.selected()};
        if((!menu.details() || menu.briefing()) && x<104)return {CampaignHitKind::previous,0,menu.selected()};
        if((!menu.details() || menu.briefing()) && x>=108 && x<208)return {CampaignHitKind::next,0,menu.selected()};
        return {};
    }
    if(menu.briefing())return {};
    if(menu.details()) {
        const unsigned spacing=menu.action_spacing();
        if(y>=100 && y<100+menu.action_count()*spacing) {
            const auto index=static_cast<unsigned>((y-100)/spacing);
            return {CampaignHitKind::action,index,menu.selected(),menu.speech_available() && index==4 && x<160};
        }
    } else if(y>=48 && y<176) {
        const auto row=(menu.selected()/8)*8+static_cast<unsigned>((y-48)/16);
        if(row<menu.catalog().entries.size())return {CampaignHitKind::row,row,menu.selected()/8};
    }
    return {};
}
inline std::optional<CampaignLaunch> campaign_activate(CampaignMenu& menu,CampaignHit hit,bool open=true) {
    switch(hit.kind) {
    case CampaignHitKind::import_pack:return menu.input(CampaignAction::import_pack);
    case CampaignHitKind::row:menu.select(hit.index);if(open)return menu.input(CampaignAction::accept);break;
    case CampaignHitKind::action:
        menu.select_action(static_cast<unsigned>(hit.index));
        return menu.input(hit.decrease?CampaignAction::left:CampaignAction::accept);
    case CampaignHitKind::back:return menu.input(CampaignAction::back);
    case CampaignHitKind::previous:if(menu.briefing())return menu.input(CampaignAction::left);if(menu.selected()>=8)menu.select((menu.selected()/8-1)*8);break;
    case CampaignHitKind::next:if(menu.briefing())return menu.input(CampaignAction::right);if((menu.selected()/8+1)*8<menu.catalog().entries.size())menu.select((menu.selected()/8+1)*8);break;
    default:break;
    }
    return {};
}
class CampaignTouch {
public:
    void reset() noexcept {active_=false;hit_={};}
    void down(const CampaignMenu& menu,std::int64_t device,std::int64_t finger,float x,float y) {
        if(active_)return;
        active_=true;device_=device;finger_=finger;hit_=campaign_hit(menu,x,y);details_=menu.details();briefing_=menu.briefing();page_=menu.briefing_page();
    }
    void cancel(std::int64_t device,std::int64_t finger) noexcept {
        if(active_ && device==device_ && finger==finger_)reset();
    }
    std::optional<CampaignLaunch> up(CampaignMenu& menu,std::int64_t device,std::int64_t finger,float x,float y) {
        if(!active_ || device!=device_ || finger!=finger_)return {};
        const auto hit=hit_;const bool matches=details_==menu.details() && briefing_==menu.briefing() && page_==menu.briefing_page() && hit==campaign_hit(menu,x,y);reset();
        return matches?campaign_activate(menu,hit):std::nullopt;
    }
private:
    bool active_{},details_{},briefing_{};std::size_t page_{};std::int64_t device_{},finger_{};CampaignHit hit_{};
};
}
