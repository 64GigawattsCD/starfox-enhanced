#pragma once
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
}
