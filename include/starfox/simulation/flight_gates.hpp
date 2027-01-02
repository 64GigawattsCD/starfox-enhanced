#pragma once
#include "starfox/state/archive.hpp"
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <utility>

namespace starfox::simulation {
// Source-tick rail coordinates. Presentation frames never advance this state.
struct FlightGate {
    std::uint32_t distance{};
    std::int32_t x{},y{},half_width{},half_height{};
};
struct GatePilot {
    std::int32_t x{},y{};
    bool active{};
    std::uint64_t incarnation{}; // Change on respawn or a discontinuous relocation.
    std::int32_t depth{}; // Signed offset from the shared rail reference, in source units.
    bool operator==(const GatePilot&) const=default;
};
struct FlightGateProgress {
    std::uint32_t distance{};
    std::array<GatePilot,2> pilots{};
    std::array<std::uint8_t,64> cleared_by{},passed_by{};
    std::size_t cleared{};
    bool initialized{},failed{};
    bool operator==(const FlightGateProgress&) const=default;
};
class OrderedFlightGates {
public:
    explicit OrderedFlightGates(std::vector<FlightGate> gates):gates_(std::move(gates)) {
        if(gates_.empty() || gates_.size()>64)throw std::invalid_argument("Expected 1..64 flight gates");
        std::uint32_t last{};
        for(const auto& gate:gates_) {
            if(gate.distance<=last || gate.distance>maximum_distance || gate.x< -32768 || gate.x>32768
                || gate.y< -32768 || gate.y>32768 || gate.half_width<1 || gate.half_width>32768
                || gate.half_height<1 || gate.half_height>32768)throw std::invalid_argument("Invalid ordered flight gate");
            last=gate.distance;
        }
    }
    // Component bytes are for embedding in the enclosing game's checked save.
    // Bind the complete gate definitions, not only the number of gates.
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;
        out(std::uint32_t{1},static_cast<std::uint8_t>(gates_.size()));
        for(const auto& gate:gates_)out(gate.distance,gate.x,gate.y,gate.half_width,gate.half_height);
        out(state_.distance,static_cast<std::uint8_t>(state_.cleared),state_.initialized,state_.failed);
        for(const auto& pilot:state_.pilots)out(pilot.x,pilot.y,pilot.active,pilot.incarnation,pilot.depth);
        out(state_.cleared_by,state_.passed_by);
        return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>2048)throw std::runtime_error("Oversized flight gate state");
        state::Reader in{bytes};std::uint32_t version{};std::uint8_t count{};
        in(version,count);
        if(version!=1 || count!=gates_.size())throw std::runtime_error("Incompatible flight gate state");
        for(const auto& expected:gates_) {
            FlightGate gate;in(gate.distance,gate.x,gate.y,gate.half_width,gate.half_height);
            if(gate.distance!=expected.distance || gate.x!=expected.x || gate.y!=expected.y
                || gate.half_width!=expected.half_width || gate.half_height!=expected.half_height)
                throw std::runtime_error("Flight gate definition changed");
        }
        FlightGateProgress restored;std::uint8_t cleared{};
        in(restored.distance,cleared,restored.initialized,restored.failed);restored.cleared=cleared;
        for(auto& pilot:restored.pilots)in(pilot.x,pilot.y,pilot.active,pilot.incarnation,pilot.depth);
        in(restored.cleared_by,restored.passed_by);in.finish();
        if(restored.distance>maximum_distance)throw std::runtime_error("Invalid flight gate distance");
        for(const auto& pilot:restored.pilots)
            if(pilot.x< -65536 || pilot.x>65536 || pilot.y< -65536 || pilot.y>65536
                || pilot.depth< -32768 || pilot.depth>32767)
                throw std::runtime_error("Invalid flight gate pilot");
        std::size_t prefix{};std::uint8_t remaining=3;
        for(std::size_t i=0;i<64;++i) {
            const auto owners=restored.cleared_by[i],passed=restored.passed_by[i];
            if(owners>3 || passed>3 || (owners&passed)!=owners
                || (passed&remaining)!=passed || (i>=gates_.size() && (owners || passed)))
                throw std::runtime_error("Invalid flight gate crossing masks");
            remaining=passed;
            if(i<gates_.size()) {
                if(i==prefix && owners)++prefix;
                if(restored.initialized && !restored.failed) {
                    if(!owners && (passed==3 || std::int64_t(restored.distance)>=std::int64_t(gates_[i].distance)+32768))
                        throw std::runtime_error("Missing flight gate failure");
                    for(unsigned p=0;p<2;++p)
                        if(std::int64_t(restored.distance)+restored.pilots[p].depth>=gates_[i].distance && !(passed&(1U<<p)))
                            throw std::runtime_error("Missing flight gate crossing");
                }
            }
        }
        if(prefix!=restored.cleared)throw std::runtime_error("Invalid flight gate clear count");
        if(!restored.initialized) {
            auto empty=FlightGateProgress{};empty.failed=restored.failed;
            if(restored!=empty)throw std::runtime_error("Nonempty uninitialized flight gate state");
        }
        state_=restored;
    }
    std::size_t size() const noexcept {return gates_.size();}
    const FlightGateProgress& state() const noexcept {return state_;}
    void fail() noexcept {state_.failed=true;}
    bool complete() const noexcept {return state_.cleared==gates_.size() && !state_.failed;}
    bool alternate_route(bool ally_rescued) const noexcept {return ally_rescued && complete();}
    void advance(std::uint32_t distance,const std::array<GatePilot,2>& pilots) {
        if(distance>maximum_distance || (state_.initialized && distance<state_.distance))throw std::invalid_argument("Flight gate distance regressed or exceeded bounds");
        for(const auto& pilot:pilots)if(pilot.x< -65536 || pilot.x>65536 || pilot.y< -65536 || pilot.y>65536
            || pilot.depth< -32768 || pilot.depth>32767)
            throw std::invalid_argument("Flight gate pilot position exceeds bounds");
        if(!state_.failed) {
            for(std::size_t index=0;index<gates_.size();++index) {
                const auto& gate=gates_[index];
                for(unsigned p=0;p<2;++p) {
                    const auto bit=std::uint8_t(1U<<p);
                    if(state_.passed_by[index]&bit)continue;
                    const auto& a=state_.pilots[p];const auto& b=pilots[p];
                    const std::int64_t after=std::int64_t(distance)+b.depth;
                    if(after<gate.distance)continue;
                    // A pilot gets one forward crossing attempt, including
                    // inactive/newly spawned ships. Never credit starting ahead.
                    state_.passed_by[index]|=bit;
                    const std::int64_t before=std::int64_t(state_.distance)+a.depth;
                    if(!state_.initialized || before>=gate.distance || !a.active || !b.active
                        || a.incarnation!=b.incarnation)continue;
                    const auto span=after-before,into=gate.distance-before;
                    const auto inside=[&](std::int32_t from,std::int32_t to,std::int32_t centre,std::int32_t half) {
                        const auto value=(std::int64_t(from)-centre)*span+(std::int64_t(to)-from)*into;
                        return value>=-std::int64_t(half)*span && value<=std::int64_t(half)*span;
                    };
                    if(inside(a.x,b.x,gate.x,gate.half_width) && inside(a.y,b.y,gate.y,gate.half_height))
                        state_.cleared_by[index]|=bit;
                }
                // Bounded depth means every possible ship has passed once
                // the reference is 32768 units beyond the plane.
                if(!state_.cleared_by[index] && (state_.passed_by[index]==3
                    || std::int64_t(distance)>=std::int64_t(gate.distance)+32768)) {
                    state_.failed=true;break;
                }
            }
            while(state_.cleared<gates_.size() && state_.cleared_by[state_.cleared])++state_.cleared;
        }
        state_.initialized=true;
        state_.distance=distance;state_.pilots=pilots;
    }
private:
    static constexpr std::uint32_t maximum_distance=1U<<24;
    std::vector<FlightGate> gates_;
    FlightGateProgress state_;
};

// Attach only at an explicit authored rail origin, never at scene creation or
// the first control-enabled frame. Native launch sequences can rebase Z.
class RailFlightGates {
public:
    explicit RailFlightGates(std::vector<FlightGate> gates,std::uint16_t maximum_step)
        :gates_(std::move(gates)),maximum_step_(maximum_step) {
        if(!maximum_step_ || maximum_step_>32767)throw std::invalid_argument("Invalid rail step bound");
    }
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;out(std::uint32_t{1},maximum_step_,previous_z_,gates_.save_state());return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>4096)throw std::runtime_error("Oversized rail flight gate state");
        state::Reader in{bytes};std::uint32_t version{};std::uint16_t step{},z{};std::vector<std::uint8_t> nested;
        in(version,step,z,nested);in.finish();
        if(version!=1 || step!=maximum_step_)throw std::runtime_error("Incompatible rail flight gate state");
        auto restored=gates_;restored.load_state(nested);
        if(!restored.state().initialized && z)throw std::runtime_error("Uninitialized rail reference");
        gates_=std::move(restored);previous_z_=z;
    }
    void fail() noexcept {gates_.fail();}
    const OrderedFlightGates& gates() const noexcept {return gates_;}
    void advance(std::uint16_t native_z,const std::array<GatePilot,2>& pilots) {
        if(gates_.state().failed || gates_.complete())return;
        if(!gates_.state().initialized) {
            gates_.advance(0,pilots);previous_z_=native_z;return;
        }
        // Unsigned subtraction supports 16-bit wrap. Backward motion appears
        // above 32767 and cannot become a large forward crossing.
        const auto delta=static_cast<std::uint16_t>(native_z-previous_z_);
        if(delta>maximum_step_ || gates_.state().distance>(1U<<24)-delta) {
            gates_.fail();return;
        }
        gates_.advance(gates_.state().distance+delta,pilots);
        previous_z_=native_z;
    }
private:
    OrderedFlightGates gates_;
    std::uint16_t maximum_step_,previous_z_{};
};

// One instance belongs to one mission attempt. The owner replaces it on retry
// or mission transition; revisiting the marker never resets collected gates.
class AuthoredFlightGates {
public:
    AuthoredFlightGates(std::uint32_t origin_cursor,std::uint16_t origin_wait,
        std::vector<FlightGate> gates,std::uint16_t maximum_step)
        :origin_cursor_(origin_cursor),origin_wait_(origin_wait),rail_(std::move(gates),maximum_step) {
        if(origin_cursor_>0xffffff || (origin_cursor_&0xffff)<0x8003
            || origin_wait_>32767 || origin_wait_<=maximum_step)
            throw std::invalid_argument("Invalid authored flight gate origin");
    }
    void fail() noexcept {if(active())rail_.fail();}
    bool active() const noexcept {return rail_.gates().state().initialized;}
    const OrderedFlightGates& gates() const noexcept {return rail_.gates();}
    void observe(std::uint32_t cursor,std::int16_t countdown,std::uint16_t native_z,
        const std::array<GatePilot,2>& pilots) {
        if(!active() && (cursor!=origin_cursor_ || countdown<0 || countdown>origin_wait_))return;
        rail_.advance(native_z,pilots);
    }
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;out(std::uint32_t{1},origin_cursor_,origin_wait_,rail_.save_state());return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>4096)throw std::runtime_error("Oversized authored flight gate state");
        state::Reader in{bytes};std::uint32_t version{},cursor{};std::uint16_t wait{};std::vector<std::uint8_t> nested;
        in(version,cursor,wait,nested);in.finish();
        if(version!=1 || cursor!=origin_cursor_ || wait!=origin_wait_)
            throw std::runtime_error("Authored flight gate origin changed");
        auto restored=rail_;restored.load_state(nested);
        if(!restored.gates().state().initialized && restored.gates().state().failed)
            throw std::runtime_error("Invalid pending authored gate failure");
        rail_=std::move(restored);
    }
private:
    std::uint32_t origin_cursor_;
    std::uint16_t origin_wait_;
    RailFlightGates rail_;
};
}
