#pragma once
#include "starfox/simulation/arena_interior.hpp"
#include "starfox/simulation/math.hpp"
#include "starfox/state/archive.hpp"
#include <algorithm>

namespace starfox::simulation {
struct SubmarineControls {
    std::int8_t throttle{},yaw{},depth{}; // Depth: -1 ascend, +1 dive.
    bool boost{},brake{},connected{true};
};
struct SubmarineWaterBounds {
    std::array<std::int32_t,3> minimum{-4096,0,-4096},maximum{4096,1024,4096}; // world units
    bool operator==(const SubmarineWaterBounds&) const = default;
};
struct SubmarineMotionState {
    std::array<std::int32_t,3> position{}; // Q8; positive Y is down.
    std::uint16_t yaw{};
    std::int16_t pitch{};
    std::int32_t speed{},vertical_speed{};
    std::uint8_t boost_energy{40};
    std::uint64_t ticks{};
    bool operator==(const SubmarineMotionState&) const = default;
};
// One persistent hull's 20 Hz movement. Ownership/world adapter selects the
// pilot and handles other hulls, weapons and transfer sockets separately.
class SubmarineMotion {
public:
    static constexpr std::array<std::int32_t,3> half_extent{64*256,48*256,64*256};
    SubmarineMotion(std::array<std::int32_t,3> position,SubmarineWaterBounds bounds={},ArenaInterior interior={})
        :bounds_(bounds),interior_(std::move(interior)) {
        interior_.validate();
        std::sort(interior_.solids.begin(),interior_.solids.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(unsigned k=0;k<3;++k)if(bounds_.minimum[k]<-8192 || bounds_.maximum[k]>8192
            || std::int64_t(bounds_.maximum[k])-bounds_.minimum[k]<=2*half_extent[k]/256)
            throw std::invalid_argument("invalid submarine water bounds");
        state_.position=position;validate(state_);
    }
    const SubmarineMotionState& state() const noexcept {return state_;}
    const ArenaMotion& motion() const noexcept {return motion_;}
    void tick(SubmarineControls input,const TrigTables& trig,bool paused=false,bool parked=false) {
        if(paused)return;
        if(state_.ticks==UINT64_MAX)throw std::overflow_error("submarine tick overflow");
        if(parked) {
            state_.speed=state_.vertical_speed=0;++state_.ticks;motion_={};return;
        }
        if(!input.connected)input={};
        auto next=state_;
        const int throttle=std::clamp<int>(input.throttle,-1,1),turn=std::clamp<int>(input.yaw,-1,1),depth=std::clamp<int>(input.depth,-1,1);
        const bool boost=throttle>0 && input.boost && !input.brake && next.boost_energy;
        const auto target=input.brake?0:throttle>0?(boost?16:10)*256:throttle<0?-4*256:0;
        next.speed=approach(next.speed,target,input.brake?512:throttle?64:32);
        if(boost)--next.boost_energy;else if((!input.boost || input.brake || throttle<=0) && next.boost_energy<40)++next.boost_energy;
        next.yaw=static_cast<std::uint16_t>(next.yaw+turn*512);
        // Slight positive buoyancy at neutral ballast; brake holds depth.
        const auto vertical_target=input.brake?0:depth?depth*6*256:-128;
        next.vertical_speed=approach(next.vertical_speed,vertical_target,input.brake?512:64);
        auto desired=next.position;
        desired[0]+=static_cast<std::int32_t>(std::int64_t(next.speed)*trig.sin_q15(next.yaw)/32768);
        desired[1]+=next.vertical_speed;
        desired[2]+=static_cast<std::int32_t>(std::int64_t(next.speed)*trig.cos_q15(next.yaw)/32768);
        std::array<bool,3> water_contact{};
        for(unsigned k=0;k<3;++k) {
            const auto bounded=std::clamp(desired[k],bounds_.minimum[k]*256+half_extent[k],bounds_.maximum[k]*256-half_extent[k]);
            water_contact[k]=bounded!=desired[k];desired[k]=bounded;
        }
        auto motion=interior_.move(next.position,desired,half_extent);
        next.position=motion.position;
        for(unsigned k=0;k<3;++k)motion.blocked[k]=motion.blocked[k] || water_contact[k];
        if(motion.blocked[0] || motion.blocked[2])next.speed=0;
        if(motion.blocked[1])next.vertical_speed=0;
        next.pitch=static_cast<std::int16_t>(approach(next.pitch,next.vertical_speed*2,256));
        ++next.ticks;validate(next);state_=next;motion_=motion;
    }
    void restore(const SubmarineMotionState& saved){validate(saved);state_=saved;motion_={};}
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;const auto binding=layout_bytes();out.fixed(std::span<const std::uint8_t>{binding});
        out(state_.position,state_.yaw,state_.pitch,state_.speed,state_.vertical_speed,state_.boost_energy,state_.ticks);
        return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>2048)throw std::invalid_argument("oversized submarine motion state");
        state::Reader in{bytes};const auto binding=layout_bytes();auto actual=binding;in.fixed(std::span<std::uint8_t>{actual});
        if(actual!=binding)throw std::invalid_argument("submarine water layout differs");
        SubmarineMotionState saved;in(saved.position,saved.yaw,saved.pitch,saved.speed,saved.vertical_speed,saved.boost_energy,saved.ticks);
        in.finish();restore(saved);
    }
private:
    SubmarineWaterBounds bounds_;ArenaInterior interior_;SubmarineMotionState state_;ArenaMotion motion_;
    static int approach(int value,int target,int step){return value<target?std::min(value+step,target):std::max(value-step,target);}
    void validate(const SubmarineMotionState& saved) const {
        if(saved.speed<-4*256 || saved.speed>16*256 || saved.vertical_speed<-6*256 || saved.vertical_speed>6*256
            || saved.pitch<-3072 || saved.pitch>3072 || saved.boost_energy>40)
            throw std::invalid_argument("invalid submarine handling state");
        for(unsigned k=0;k<3;++k)if(saved.position[k]<bounds_.minimum[k]*256+half_extent[k]
            || saved.position[k]>bounds_.maximum[k]*256-half_extent[k])throw std::invalid_argument("submarine outside water volume");
        if(interior_.sweep(saved.position,saved.position,half_extent,ArenaContactMode::enter))
            throw std::invalid_argument("submarine embedded in scenery");
    }
    std::vector<std::uint8_t> layout_bytes() const {
        state::Writer out;out(std::uint32_t{0x31425553},bounds_.minimum,bounds_.maximum,std::uint8_t(interior_.solids.size()));
        for(const auto& solid:interior_.solids)out(solid.id,solid.minimum,solid.maximum);return out.bytes();
    }
};
}
