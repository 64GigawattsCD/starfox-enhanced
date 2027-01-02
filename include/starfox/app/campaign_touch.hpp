#pragma once
#include "starfox/app/touch_overlay.hpp"
#include "starfox/input/arena_aim.hpp"
#include <unordered_map>

namespace starfox::app {
// Fire captures its finger only on DOWN. Other fingers retain native hit testing.
// Context changes cancel gestures so ejection cannot carry tank aim into flight.
class CampaignTouch {
public:
    void tank_aim(bool enabled,bool swapped=false) noexcept {
        const auto fire=swapped?input::a:input::b;
        if(enabled!=tank_ || fire!=fire_){reset();tank_=enabled;fire_=fire;}
    }
    void reset() noexcept {fingers_.clear();}
    void release(std::int64_t id) noexcept {fingers_.erase(id);}
    void update(std::int64_t id,float x,float y,const TouchOverlayLayout& layout,bool down) {
        if(!std::isfinite(x) || !std::isfinite(y) || x<0 || x>1 || y<0 || y>1){release(id);return;}
        auto found=fingers_.find(id);
        if(down) {
            if(found!=fingers_.end())return;
            const auto mask=layout.hit_test(x,y);
            fingers_.emplace(id,Finger{mask,tank_ && bool(mask&fire_),x*layout.width,y*layout.height});
            return;
        }
        if(found==fingers_.end())return; // Never resurrect a canceled contact.
        auto& finger=found->second;
        finger.mask=finger.aim?fire_|input::drag_aim(x*layout.width-finger.x,
            y*layout.height-finger.y,layout.action_unit*0.45F):layout.hit_test(x,y);
    }
    input::ButtonMask buttons() const noexcept {
        input::ButtonMask result{};for(const auto& [id,finger]:fingers_)result|=finger.mask;return result;
    }
private:
    struct Finger {input::ButtonMask mask{};bool aim{};float x{},y{};};
    std::unordered_map<std::int64_t,Finger> fingers_;
    bool tank_{};input::ButtonMask fire_{input::b};
};
}
