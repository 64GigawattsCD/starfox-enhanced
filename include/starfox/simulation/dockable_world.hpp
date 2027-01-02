#pragma once
#include "starfox/simulation/dockable_vehicles.hpp"
#include "starfox/simulation/arena_interior.hpp"
#include <cstdlib>

namespace starfox::simulation {
using DockPoint=std::array<std::int32_t,3>;
// Authored body spawn/geometry in world units. Runtime body/core positions are Q8.
// The socket/egress corridor is the body's authored opening; other hulls remain
// solid. Rotation, chassis forces and submerged route transfers need adapters.
struct DockSite {
    DockBodyDefinition body;
    DockPoint position{},half_extent{32,32,32},socket_offset{0,-48,0},egress_offset{0,-112,0};
    std::int32_t capture_half_extent{16};
    bool operator==(const DockSite&) const = default;
};
struct DockWorldInput {
    DockPoint desired_position{};
    DockingRequest action{};
    DockPoint body_displacement{}; // Q8 proposal from the owning pilot's chassis physics.
};
enum class DockClearance : std::uint8_t { clear, blocked, outside_socket };
struct DockWorldResult {
    DockingResult ownership{};
    DockClearance clearance{};
};
class DockableWorld {
public:
    static constexpr DockPoint core_half_extent{24*256,24*256,24*256};
    DockableWorld(std::vector<DockSite> sites,ArenaInterior interior,
                  std::array<DockPoint,2> cores,unsigned players=2)
        : sites_(sorted(std::move(sites))),interior_(std::move(interior)),
          ownership_(definitions(sites_),players),cores_(cores) {
        interior_.validate();
        std::sort(interior_.solids.begin(),interior_.solids.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& site:sites_){validate_site(site);body_positions_.push_back(scaled(site.position));}
        validate_bodies();
        validate_cores(ownership_,cores_);
    }
    const DockingState& ownership() const noexcept {return ownership_.state();}
    const std::array<DockPoint,2>& cores() const noexcept {return cores_;}
    const std::vector<DockSite>& sites() const noexcept {return sites_;}
    const std::vector<DockPoint>& body_positions() const noexcept {return body_positions_;}
    // Source-tick inputs supply free-flight endpoints and occupied chassis
    // displacements. Chassis proposals resolve P1 then P2 before docking/ejection.
    // Blocked motion stays at its previous position. Forces, terrain response and
    // sliding belong to the movement adapter. The entire tick commits atomically.
    std::array<DockWorldResult,2> tick(const std::array<DockWorldInput,2>& inputs,bool paused=false) {
        if(paused)return {};
        auto candidate=*this;
        auto results=candidate.tick_impl(inputs);
        *this=std::move(candidate);return results;
    }
private:
    std::array<DockWorldResult,2> tick_impl(const std::array<DockWorldInput,2>& inputs) {
        std::array<DockWorldResult,2> results{};
        advance_bodies(inputs,results);
        auto next=ownership_;auto positions=cores_;std::array<DockingRequest,2> requests{};
        std::array<DockPoint,2> destinations=cores_;
        for(unsigned p=0;p<2;++p) {
            const auto& core=ownership_.state().cores[p];requests[p]=inputs[p].action;
            if(!core.enabled || !core.health)continue;
            if(core.body) {
                const auto i=index(core.body);const bool wreck=!ownership_.state().bodies[i].health;
                if(wreck){requests[p].eject=true;requests[p].connected=true;}
                if(requests[p].eject && requests[p].connected) {
                    destinations[p]=world_point(i,sites_[i].egress_offset);
                    if(blocked(cores_[p],destinations[p],core.body)) {
                        requests[p].eject=false;requests[p].body=0;results[p].clearance=DockClearance::blocked;
                    }
                }
                continue;
            }
            if(!requests[p].connected)continue;
            const auto desired=inputs[p].desired_position;validate_point(desired);
            for(unsigned a=0;a<3;++a)if(std::abs(std::int64_t(desired[a])-cores_[p][a])>128*256)
                throw std::invalid_argument("dockable core motion exceeds source-tick bound");
            if(!blocked(cores_[p],desired,0))positions[p]=desired;
            else results[p].clearance=DockClearance::blocked;
            if(requests[p].body && !requests[p].eject) {
                const auto found=std::find_if(sites_.begin(),sites_.end(),[&](const auto& s){return s.body.id==requests[p].body;});
                if(found==sites_.end())continue; // Ownership returns unavailable.
                const auto& site=*found;const auto body_index=static_cast<unsigned>(found-sites_.begin());ArenaSolid capture;capture.id=1;
                for(unsigned a=0;a<3;++a){capture.minimum[a]=site.socket_offset[a]-site.capture_half_extent;capture.maximum[a]=site.socket_offset[a]+site.capture_half_extent;}
                auto hit=ArenaInterior{{capture}}.sweep(relative(cores_[p],body_positions_[body_index]),relative(desired,body_positions_[body_index]));
                if(hit)for(unsigned a=0;a<3;++a)hit->position[a]+=body_positions_[body_index][a];
                destinations[p]=world_point(body_index,site.socket_offset);
                if(!hit){requests[p].body=0;results[p].clearance=DockClearance::outside_socket;}
                else if(blocked(cores_[p],hit->position,0) || blocked(hit->position,destinations[p],site.body.id)) {
                    requests[p].body=0;results[p].clearance=DockClearance::blocked;
                } else results[p].clearance=DockClearance::clear;
            }
        }
        const auto ownership_results=next.tick(requests);
        for(unsigned p=0;p<2;++p) {
            results[p].ownership=ownership_results[p];
            if(ownership_results[p]==DockingResult::docked || ownership_results[p]==DockingResult::ejected)positions[p]=destinations[p];
        }
        validate_cores(next,positions);ownership_=std::move(next);cores_=positions;return results;
    }
public:
    // Respawn only a dead enabled core, and only at a clear authored point.
    bool revive_core(unsigned pilot,DockPoint position) {
        if(pilot>=2 || !ownership().cores[pilot].enabled || ownership().cores[pilot].health)
            throw std::invalid_argument("core is not awaiting respawn");
        validate_point(position);
        if(blocked(position,position,0))return false;
        auto next=ownership_;auto state=next.state();state.cores[pilot].health=100;
        next.restore(state);auto positions=cores_;positions[pilot]=position;
        validate_cores(next,positions);ownership_=std::move(next);cores_=positions;return true;
    }
    void damage_body(std::uint32_t id,unsigned damage){ownership_.damage_body(id,damage);}
    void damage_core(unsigned pilot,unsigned damage){ownership_.damage_core(pilot,damage);}
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;out(std::uint32_t{2});write_layout(out);
        for(const auto& body:body_positions_)out(body);
        out(ownership_.save_state(),cores_);return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>8192)throw std::runtime_error("oversized dockable world state");
        state::Reader in{bytes};std::uint32_t version{};in(version);
        if(version!=1 && version!=2)throw std::runtime_error("incompatible dockable world state");
        state::Writer layout;write_layout(layout);
        for(const auto expected:layout.bytes()){std::uint8_t got{};in(got);if(got!=expected)throw std::runtime_error("dockable geometry changed");}
        auto candidate=*this;
        for(unsigned i=0;i<sites_.size();++i) {
            if(version==2)in(candidate.body_positions_[i]);
            else candidate.body_positions_[i]=scaled(sites_[i].position);
        }
        std::vector<std::uint8_t> owner;in(owner,candidate.cores_);in.finish();
        candidate.ownership_.load_state(owner);candidate.validate_bodies();
        candidate.validate_cores(candidate.ownership_,candidate.cores_);
        *this=std::move(candidate);
    }
private:
    std::vector<DockSite> sites_;ArenaInterior interior_;DockableVehicles ownership_;
    std::array<DockPoint,2> cores_;
    std::vector<DockPoint> body_positions_;
    static std::vector<DockSite> sorted(std::vector<DockSite> sites) {
        std::sort(sites.begin(),sites.end(),[](const auto& a,const auto& b){return a.body.id<b.body.id;});return sites;
    }
    static std::vector<DockBodyDefinition> definitions(const std::vector<DockSite>& sites) {
        std::vector<DockBodyDefinition> result;for(const auto& s:sites)result.push_back(s.body);return result;
    }
    static DockPoint scaled(DockPoint point){for(auto& value:point)value*=256;return point;}
    static DockPoint point(const DockSite& s,DockPoint offset){for(unsigned a=0;a<3;++a)offset[a]+=s.position[a];return scaled(offset);}
    static void validate_point(DockPoint p){for(const auto value:p)if(value< -8192*256 || value>8192*256)throw std::invalid_argument("dockable position out of bounds");}
    static void validate_site(const DockSite& s) {
        if(s.body.kind==DockBodyKind::submarine)throw std::invalid_argument("submarine docking needs an authored upper/lower route adapter");
        if(s.capture_half_extent<1 || s.capture_half_extent>64)throw std::invalid_argument("invalid socket capture volume");
        for(unsigned a=0;a<3;++a) {
            if(s.position[a]<-8000 || s.position[a]>8000 || s.half_extent[a]<1 || s.half_extent[a]>128
                || s.socket_offset[a]<-256 || s.socket_offset[a]>256 || s.egress_offset[a]<-512 || s.egress_offset[a]>512)
                throw std::invalid_argument("invalid dockable site");
            if(s.position[a]+s.socket_offset[a]-s.capture_half_extent< -8192 || s.position[a]+s.socket_offset[a]+s.capture_half_extent>8192)
                throw std::invalid_argument("socket capture out of bounds");
        }
        validate_point(point(s,s.egress_offset));
        bool outward=false;
        for(unsigned a=0;a<3;++a)outward|=
            (s.socket_offset[a]>=s.half_extent[a] && s.egress_offset[a]>=s.socket_offset[a]+24)
            || (s.socket_offset[a]<=-s.half_extent[a] && s.egress_offset[a]<=s.socket_offset[a]-24);
        if(!outward)throw std::invalid_argument("socket egress must lead outward from hull");
        if(s.socket_offset==s.egress_offset)throw std::invalid_argument("ejection must leave socket");
        // A free core at egress must be outside its original hull.
        bool outside=false;for(unsigned a=0;a<3;++a)outside|=std::abs(s.egress_offset[a])>=s.half_extent[a]+24;
        if(!outside)throw std::invalid_argument("ejection ends inside body");
    }
    ArenaSolid body_box(unsigned i) const {
        ArenaSolid box;box.id=i+1;
        for(unsigned a=0;a<3;++a){box.minimum[a]=-sites_[i].half_extent[a];box.maximum[a]=sites_[i].half_extent[a];}return box;
    }
    static DockPoint relative(DockPoint value,DockPoint origin) {
        for(unsigned a=0;a<3;++a)value[a]-=origin[a];return value;
    }
    DockPoint world_point(std::size_t i,DockPoint offset) const {
        for(unsigned a=0;a<3;++a)offset[a]=body_positions_[i][a]+offset[a]*256;return offset;
    }
    bool body_contact(unsigned i,DockPoint from,DockPoint to,DockPoint half_extent) const {
        return ArenaInterior{{body_box(i)}}.sweep(relative(from,body_positions_[i]),relative(to,body_positions_[i]),half_extent,ArenaContactMode::enter).has_value();
    }
    void validate_body_position(unsigned i) const {
        for(unsigned a=0;a<3;++a) {
            const auto pos=body_positions_[i][a];const auto& site=sites_[i];
            if(pos< -8000*256 || pos>8000*256
                || pos+(site.socket_offset[a]-site.capture_half_extent)*256< -8192*256
                || pos+(site.socket_offset[a]+site.capture_half_extent)*256>8192*256)
                throw std::invalid_argument("moving body out of bounds");
        }
        validate_point(world_point(i,sites_[i].egress_offset));
    }
    void validate_bodies() const {
        for(unsigned i=0;i<sites_.size();++i) {
            validate_body_position(i);const auto position=body_positions_[i],extent=scaled(sites_[i].half_extent);
            if(interior_.sweep(position,position,extent,ArenaContactMode::enter))throw std::invalid_argument("dockable hull intersects scene");
            for(unsigned j=0;j<i;++j)if(body_contact(j,position,position,extent))throw std::invalid_argument("dockable hulls overlap");
        }
    }
    // P1 then P2 resolves simultaneous chassis proposals deterministically.
    // Use local Q8 queries against body boxes, preserving sub-unit motion.
    void advance_bodies(const std::array<DockWorldInput,2>& inputs,std::array<DockWorldResult,2>& results) {
        for(unsigned p=0;p<2;++p) {
            const auto& core=ownership_.state().cores[p];
            if(!core.enabled || !core.health || !core.body || !inputs[p].action.connected || inputs[p].action.eject)continue;
            const auto i=static_cast<unsigned>(index(core.body));if(!ownership_.state().bodies[i].health)continue;
            const auto from=body_positions_[i];auto to=from;
            for(unsigned a=0;a<3;++a) {
                const auto delta=inputs[p].body_displacement[a];
                if(delta< -64*256 || delta>64*256)throw std::invalid_argument("chassis motion exceeds source-tick bound");
                to[a]+=delta;
            }
            if(to==from)continue;
            const auto extent=scaled(sites_[i].half_extent);
            auto core_to=cores_[p];for(unsigned a=0;a<3;++a)core_to[a]+=to[a]-from[a];
            bool obstructed=interior_.sweep(from,to,extent,ArenaContactMode::enter).has_value() || blocked(cores_[p],core_to,core.body);
            for(unsigned j=0;j<sites_.size();++j)if(j!=i)obstructed|=body_contact(j,from,to,extent);
            for(unsigned other=0;other<2;++other)if(other!=p && ownership_.state().cores[other].enabled && ownership_.state().cores[other].health) {
                ArenaSolid other_core{1,{-24,-24,-24},{24,24,24}};
                obstructed|=ArenaInterior{{other_core}}.sweep(relative(from,cores_[other]),relative(to,cores_[other]),extent,ArenaContactMode::enter).has_value();
            }
            if(obstructed){results[p].clearance=DockClearance::blocked;continue;}
            body_positions_[i]=to;validate_body_position(i);cores_[p]=core_to;
        }
    }
    bool blocked(DockPoint from,DockPoint to,std::uint32_t ignore) const {
        if(interior_.sweep(from,to,core_half_extent,ArenaContactMode::enter))return true;
        for(unsigned i=0;i<sites_.size();++i)if(sites_[i].body.id!=ignore)
            if(body_contact(i,from,to,core_half_extent))return true;
        return false;
    }
    std::size_t index(std::uint32_t id) const {
        for(std::size_t i=0;i<sites_.size();++i)if(sites_[i].body.id==id)return i;
        throw std::invalid_argument("unknown dockable site");
    }
    void validate_cores(const DockableVehicles& owners,const std::array<DockPoint,2>& positions) const {
        for(unsigned p=0;p<2;++p) {
            validate_point(positions[p]);const auto& core=owners.state().cores[p];
            if(!core.enabled || !core.health)continue;
            if(core.body && positions[p]!=world_point(index(core.body),sites_[index(core.body)].socket_offset))
                throw std::invalid_argument("docked core is outside its socket");
            if(blocked(positions[p],positions[p],core.body))throw std::invalid_argument("saved core intersects world");
        }
    }
    void write_layout(state::Writer& out) const {
        out(static_cast<std::uint8_t>(sites_.size()));
        for(const auto& s:sites_)out(s.body.id,s.body.kind,s.body.maximum_health,s.position,s.half_extent,s.socket_offset,s.egress_offset,s.capture_half_extent);
        out(static_cast<std::uint8_t>(interior_.solids.size()));
        for(const auto& solid:interior_.solids)out(solid.id,solid.minimum,solid.maximum);
    }
};
}
