#pragma once
#include "starfox/state/archive.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace starfox::simulation {
// Ownership foundation only. The stage adapter must confirm swept approach and
// egress clearance before submitting a transaction; this class cannot move a
// craft, create bodies, or approve underwater flight. Call once per source tick.
enum class DockBodyKind : std::uint8_t { mech, tank, submarine };
struct DockBodyDefinition {
    std::uint32_t id{};
    DockBodyKind kind{};
    std::uint16_t maximum_health{100};
    bool operator==(const DockBodyDefinition&) const = default;
};
struct DockBodyState {
    std::uint32_t id{};
    std::uint16_t health{100};
    bool operator==(const DockBodyState&) const = default;
};
struct DockCoreState {
    std::uint32_t body{}; // Zero means independently controlled Arwing.
    std::uint16_t health{100};
    bool enabled{true};
    bool operator==(const DockCoreState&) const = default;
};
struct DockingState {
    std::vector<DockBodyDefinition> layout;
    std::vector<DockBodyState> bodies;
    std::array<DockCoreState,2> cores{};
    std::uint64_t ticks{};
    bool operator==(const DockingState&) const = default;
};
struct DockingRequest {
    std::uint32_t body{}; // Explicit confirmed socket, never nearest-body search.
    bool eject{};
    bool connected{true};
};
enum class DockingResult : std::uint8_t {
    none, docked, ejected, unavailable, occupied, already_docked, disconnected
};
class DockableVehicles {
public:
    static constexpr unsigned capacity=32;
    explicit DockableVehicles(std::vector<DockBodyDefinition> layout,unsigned players=2) {
        if(players<1 || players>2 || layout.empty() || layout.size()>capacity)
            throw std::invalid_argument("invalid dockable body layout");
        std::sort(layout.begin(),layout.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        std::uint32_t previous{};
        for(const auto& body:layout) {
            if(!body.id || body.id==previous || static_cast<unsigned>(body.kind)>2 || !body.maximum_health || body.maximum_health>10000)
                throw std::invalid_argument("invalid dockable body definition");
            previous=body.id;state_.bodies.push_back({body.id,body.maximum_health});
        }
        state_.layout=std::move(layout);
        state_.cores[1].enabled=players==2;
        if(players==1)state_.cores[1].health=0;
        players_=players;
    }
    const DockingState& state() const noexcept {return state_;}
    // Returns 0 for empty, 1/2 for a pilot. Unknown IDs are rejected.
    unsigned occupant(std::uint32_t id) const {
        index(id);
        for(unsigned p=0;p<2;++p)if(state_.cores[p].body==id)return p+1;
        return 0;
    }
    // Ejections precede docking. P1 wins same-tick competition for an empty
    // body, independent of authored storage order. Disconnection retains ownership.
    std::array<DockingResult,2> tick(const std::array<DockingRequest,2>& requests,bool paused=false) {
        std::array<DockingResult,2> results{};
        if(paused)return results;
        if(state_.ticks==UINT64_MAX)throw std::overflow_error("dockable tick overflow");
        for(unsigned p=0;p<2;++p) {
            const auto& request=requests[p];auto& core=state_.cores[p];
            if(!request.connected){results[p]=DockingResult::disconnected;continue;}
            if(!core.enabled || !core.health){if(request.eject || request.body)results[p]=DockingResult::unavailable;continue;}
            if(request.eject && core.body){core.body=0;results[p]=DockingResult::ejected;}
        }
        for(unsigned p=0;p<2;++p) {
            const auto& request=requests[p];auto& core=state_.cores[p];
            if(!request.connected || !core.enabled || !core.health || request.eject || !request.body)continue;
            if(core.body){results[p]=DockingResult::already_docked;continue;}
            const auto found=std::find_if(state_.bodies.begin(),state_.bodies.end(),[&](const auto& b){return b.id==request.body;});
            if(found==state_.bodies.end() || !found->health){results[p]=DockingResult::unavailable;continue;}
            if(occupant(request.body)){results[p]=DockingResult::occupied;continue;}
            core.body=request.body;results[p]=DockingResult::docked;
        }
        ++state_.ticks;return results;
    }
    // Damage never transfers to the other hull and docking never replenishes it.
    // A wreck may retain its live core until the adapter supplies a safe ejection.
    void damage_body(std::uint32_t id,unsigned damage) {
        auto& health=state_.bodies[index(id)].health;
        health=static_cast<std::uint16_t>(damage>=health?0:health-damage);
    }
    void damage_core(unsigned pilot,unsigned damage) {
        if(pilot>=players_)throw std::invalid_argument("invalid core pilot");
        auto& core=state_.cores[pilot];
        core.health=static_cast<std::uint16_t>(damage>=core.health?0:core.health-damage);
        if(!core.health)core.body=0;
    }
    // Component format for an enclosing checked game save, not raw C++ bytes.
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;out(std::uint32_t{1},static_cast<std::uint8_t>(state_.layout.size()));
        for(unsigned i=0;i<state_.layout.size();++i) {
            const auto& d=state_.layout[i];const auto& b=state_.bodies[i];
            out(d.id,d.kind,d.maximum_health,b.id,b.health);
        }
        out(state_.ticks);
        for(const auto& core:state_.cores)out(core.body,core.health,core.enabled);
        return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>1024)throw std::runtime_error("oversized dockable state");
        state::Reader in{bytes};std::uint32_t version{};std::uint8_t count{};
        in(version,count);
        if(version!=1 || count!=state_.layout.size())throw std::runtime_error("incompatible dockable state");
        DockingState saved;saved.layout.resize(count);saved.bodies.resize(count);
        for(unsigned i=0;i<count;++i) {
            auto& d=saved.layout[i];auto& b=saved.bodies[i];
            in(d.id,d.kind,d.maximum_health,b.id,b.health);
        }
        in(saved.ticks);
        for(auto& core:saved.cores)in(core.body,core.health,core.enabled);
        in.finish();restore(saved);
    }
    // Typed state only; never deserialize raw struct bytes. Binding is exact,
    // including kind/max health. Invalid restore leaves live state untouched.
    void restore(const DockingState& saved) {
        if(saved.layout!=state_.layout || saved.bodies.size()!=state_.bodies.size())
            throw std::invalid_argument("dockable save layout differs");
        for(unsigned i=0;i<saved.bodies.size();++i)
            if(saved.bodies[i].id!=state_.bodies[i].id || saved.bodies[i].health>state_.layout[i].maximum_health)
                throw std::invalid_argument("invalid saved body");
        for(unsigned p=0;p<2;++p) {
            const auto& core=saved.cores[p];
            if(core.enabled!=(p<players_) || core.health>100 || (!core.enabled && core.health) || ((!core.enabled || !core.health) && core.body))
                throw std::invalid_argument("invalid saved core");
            if(core.body)index(core.body);
        }
        if(saved.cores[0].body && saved.cores[0].body==saved.cores[1].body)
            throw std::invalid_argument("duplicate saved occupancy");
        state_=saved;
    }
private:
    unsigned players_{};
    DockingState state_;
    std::size_t index(std::uint32_t id) const {
        for(std::size_t i=0;i<state_.bodies.size();++i)if(state_.bodies[i].id==id)return i;
        throw std::invalid_argument("unknown dockable body");
    }
};
}
