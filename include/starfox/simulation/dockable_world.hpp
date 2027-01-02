#pragma once
#include "starfox/simulation/dockable_vehicles.hpp"
#include "starfox/simulation/arena_interior.hpp"
#include <cstdlib>

namespace starfox::simulation {
using DockPoint=std::array<std::int32_t,3>;
// Fixed authored body placement, in world units. Runtime core positions are Q8.
// The socket/egress corridor is the body's authored opening; other hulls remain
// solid. Moving/rotating chassis and submerged route transfers need adapters.
struct DockSite {
    DockBodyDefinition body;
    DockPoint position{},half_extent{32,32,32},socket_offset{0,-48,0},egress_offset{0,-112,0};
    std::int32_t capture_half_extent{16};
    bool operator==(const DockSite&) const = default;
};
struct DockWorldInput {
    DockPoint desired_position{};
    DockingRequest action{};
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
        for(const auto& site:sites_)validate_site(site);
        for(unsigned i=0;i<sites_.size();++i) {
            const auto hull=body_box(i);ArenaInterior box{{hull}};
            if(interior_.sweep(scaled(sites_[i].position),scaled(sites_[i].position),scaled(sites_[i].half_extent),ArenaContactMode::enter))
                throw std::invalid_argument("dockable hull intersects scene");
            for(unsigned j=0;j<i;++j)
                if(box.sweep(scaled(sites_[j].position),scaled(sites_[j].position),scaled(sites_[j].half_extent),ArenaContactMode::enter))
                    throw std::invalid_argument("dockable hulls overlap");
        }
        validate_cores(ownership_,cores_);
    }
    const DockingState& ownership() const noexcept {return ownership_.state();}
    const std::array<DockPoint,2>& cores() const noexcept {return cores_;}
    const std::vector<DockSite>& sites() const noexcept {return sites_;}
    // Each input is a source-tick proposed flight endpoint. This adapter prevents
    // tunneling; rejected free flight stays at its previous position. It does
    // not replace the existing flight acceleration/terrain/slide calculation.
    std::array<DockWorldResult,2> tick(const std::array<DockWorldInput,2>& inputs,bool paused=false) {
        std::array<DockWorldResult,2> results{};if(paused)return results;
        auto next=ownership_;auto positions=cores_;std::array<DockingRequest,2> requests{};
        std::array<DockPoint,2> destinations=cores_;
        for(unsigned p=0;p<2;++p) {
            const auto& core=ownership_.state().cores[p];requests[p]=inputs[p].action;
            if(!core.enabled || !core.health)continue;
            if(core.body) {
                const auto i=index(core.body);const bool wreck=!ownership_.state().bodies[i].health;
                if(wreck){requests[p].eject=true;requests[p].connected=true;}
                if(requests[p].eject && requests[p].connected) {
                    destinations[p]=point(sites_[i],sites_[i].egress_offset);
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
                const auto& site=*found;ArenaSolid capture;capture.id=1;
                for(unsigned a=0;a<3;++a){capture.minimum[a]=site.position[a]+site.socket_offset[a]-site.capture_half_extent;capture.maximum[a]=site.position[a]+site.socket_offset[a]+site.capture_half_extent;}
                const auto hit=ArenaInterior{{capture}}.sweep(cores_[p],desired);
                destinations[p]=point(site,site.socket_offset);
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
    void damage_body(std::uint32_t id,unsigned damage){ownership_.damage_body(id,damage);}
    void damage_core(unsigned pilot,unsigned damage){ownership_.damage_core(pilot,damage);}
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;out(std::uint32_t{1});write_layout(out);
        out(ownership_.save_state(),cores_);return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>8192)throw std::runtime_error("oversized dockable world state");
        state::Reader in{bytes};std::uint32_t version{};in(version);
        if(version!=1)throw std::runtime_error("incompatible dockable world state");
        state::Writer layout;write_layout(layout);
        for(const auto expected:layout.bytes()){std::uint8_t got{};in(got);if(got!=expected)throw std::runtime_error("dockable geometry changed");}
        std::vector<std::uint8_t> owner;std::array<DockPoint,2> positions;in(owner,positions);in.finish();
        auto next=ownership_;next.load_state(owner);validate_cores(next,positions);
        ownership_=std::move(next);cores_=positions;
    }
private:
    std::vector<DockSite> sites_;ArenaInterior interior_;DockableVehicles ownership_;
    std::array<DockPoint,2> cores_;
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
        for(unsigned a=0;a<3;++a){box.minimum[a]=sites_[i].position[a]-sites_[i].half_extent[a];box.maximum[a]=sites_[i].position[a]+sites_[i].half_extent[a];}return box;
    }
    bool blocked(DockPoint from,DockPoint to,std::uint32_t ignore) const {
        if(interior_.sweep(from,to,core_half_extent,ArenaContactMode::enter))return true;
        for(unsigned i=0;i<sites_.size();++i)if(sites_[i].body.id!=ignore)
            if(ArenaInterior{{body_box(i)}}.sweep(from,to,core_half_extent,ArenaContactMode::enter))return true;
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
            if(core.body && positions[p]!=point(sites_[index(core.body)],sites_[index(core.body)].socket_offset))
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
