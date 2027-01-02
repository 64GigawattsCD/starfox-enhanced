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
    std::uint32_t incarnation{}; // Change on respawn or a discontinuous relocation.
    bool operator==(const GatePilot&) const=default;
};
struct FlightGateProgress {
    std::uint32_t distance{};
    std::array<GatePilot,2> pilots{};
    std::array<std::uint8_t,64> cleared_by{};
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
    bool complete() const noexcept {return state_.cleared==gates_.size() && !state_.failed;}
    bool alternate_route(bool ally_rescued) const noexcept {return ally_rescued && complete();}
    void advance(std::uint32_t distance,const std::array<GatePilot,2>& pilots) {
        if(distance>maximum_distance || (state_.initialized && distance<state_.distance))throw std::invalid_argument("Flight gate distance regressed or exceeded bounds");
        for(const auto& pilot:pilots)if(pilot.x< -65536 || pilot.x>65536 || pilot.y< -65536 || pilot.y>65536)
            throw std::invalid_argument("Flight gate pilot position exceeds bounds");
        if(!state_.initialized) {
            state_.initialized=true;state_.failed=distance>=gates_.front().distance;
        } else if(!state_.failed && distance>state_.distance) {
            while(state_.cleared<gates_.size() && gates_[state_.cleared].distance<=distance) {
                const auto& gate=gates_[state_.cleared];std::uint8_t contributors{};
                const std::int64_t span=distance-state_.distance,into=gate.distance-state_.distance;
                for(unsigned p=0;p<2;++p) {
                    const auto& a=state_.pilots[p];const auto& b=pilots[p];
                    if(!a.active || !b.active || a.incarnation!=b.incarnation)continue;
                    // Rational intersection, without division or rounding near
                    // aperture edges. Bounds above keep products within int64.
                    const auto inside=[&](std::int32_t before,std::int32_t after,std::int32_t centre,std::int32_t half) {
                        const auto value=(std::int64_t(before)-centre)*span+(std::int64_t(after)-before)*into;
                        return value>=-std::int64_t(half)*span && value<=std::int64_t(half)*span;
                    };
                    if(inside(a.x,b.x,gate.x,gate.half_width) && inside(a.y,b.y,gate.y,gate.half_height))contributors|=std::uint8_t(1U<<p);
                }
                if(!contributors){state_.failed=true;break;}
                state_.cleared_by[state_.cleared++]=contributors;
            }
        }
        state_.distance=distance;state_.pilots=pilots;
    }
private:
    static constexpr std::uint32_t maximum_distance=1U<<24;
    std::vector<FlightGate> gates_;
    FlightGateProgress state_;
};
}
