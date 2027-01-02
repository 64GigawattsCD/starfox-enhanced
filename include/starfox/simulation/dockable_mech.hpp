#pragma once
#include "starfox/simulation/dockable_world.hpp"
#include "starfox/simulation/all_range.hpp"

namespace starfox::simulation {
struct DockMechDrive {
    std::uint16_t yaw{};
    std::int16_t pitch{};
    std::int32_t speed{};
    std::uint8_t boost_energy{40};
    bool operator==(const DockMechDrive&) const = default;
};
// Source controls for actual separately owned mech bodies. Free-flight endpoints
// come from the existing flight controller; this class never folds a core into
// a walker. A target ID is explicit, while Transform is edge-triggered per pilot.
class DockableMechs {
public:
    DockableMechs(DockableWorld world,ArenaTerrain terrain={},AllRangeBounds bounds={})
        :world_(std::move(world)),terrain_(terrain),bounds_(bounds),drives_(world_.sites().size()) {
        terrain_.validate();
        if(bounds.half_width<256 || bounds.half_width>8000 || bounds.height<256 || bounds.height>8192
            || (!terrain.flat() && bounds.half_width!=ArenaTerrain::half_width))throw std::invalid_argument("invalid mech bounds");
        const auto peak=*std::max_element(terrain_.elevations.begin(),terrain_.elevations.end());
        for(const auto& site:world_.sites())
            if(site.socket_offset[1]>-site.half_extent[1] || site.egress_offset[1]>=site.socket_offset[1]
                || peak+site.half_extent[1]-site.egress_offset[1]>bounds_.height
                || site.body.kind!=DockBodyKind::mech || site.half_extent[0]!=site.half_extent[2]
                || site.socket_offset[0] || site.socket_offset[2] || site.egress_offset[0] || site.egress_offset[2])
                throw std::invalid_argument("mech driver needs an upright mech with a central socket/egress");
        validate();
    }
    const DockableWorld& world() const noexcept {return world_;}
    const std::vector<DockMechDrive>& drives() const noexcept {return drives_;}
    bool revive_core(unsigned pilot,DockPoint position) {
        auto next=*this;
        if(!next.world_.revive_core(pilot,position))return false;
        next.validate();*this=std::move(next);return true;
    }
    void damage_body(std::uint32_t id,unsigned damage){world_.damage_body(id,damage);}
    void damage_core(unsigned pilot,unsigned damage){
        if(pilot>=2)throw std::invalid_argument("invalid mech pilot");
        const auto body=world_.ownership().cores[pilot].body;world_.damage_core(pilot,damage);
        if(body && !world_.ownership().cores[pilot].body)drives_[index(body)].speed=0;
    }
    std::array<DockWorldResult,2> tick(const std::array<AllRangeControls,2>& controls,
        const std::array<DockPoint,2>& flight_endpoints,const std::array<std::uint32_t,2>& targets,
        const TrigTables& trig,bool paused=false) {
        if(paused)return {};
        auto next=*this;auto result=next.advance(controls,flight_endpoints,targets,trig);
        next.validate();*this=std::move(next);return result;
    }
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;out(std::uint32_t{1},bounds_.half_width,bounds_.height,terrain_.elevations,world_.save_state());
        for(const auto& d:drives_)out(d.yaw,d.pitch,d.speed,d.boost_energy);
        out(held_,connected_);return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>16384)throw std::runtime_error("oversized mech controller save");
        state::Reader in{bytes};std::uint32_t version{};AllRangeBounds bounds;ArenaTerrain terrain;
        in(version,bounds.half_width,bounds.height,terrain.elevations);
        if(version!=1 || bounds.half_width!=bounds_.half_width || bounds.height!=bounds_.height || terrain!=terrain_)
            throw std::runtime_error("mech terrain/bounds changed");
        auto next=*this;std::vector<std::uint8_t> world;in(world);next.world_.load_state(world);
        for(auto& d:next.drives_)in(d.yaw,d.pitch,d.speed,d.boost_energy);
        in(next.held_,next.connected_);in.finish();next.validate();*this=std::move(next);
    }
private:
    DockableWorld world_;ArenaTerrain terrain_;AllRangeBounds bounds_;std::vector<DockMechDrive> drives_;
    std::array<bool,2> held_{};std::array<bool,2> connected_{true,true};
    unsigned index(std::uint32_t id) const {
        for(unsigned i=0;i<world_.sites().size();++i)if(world_.sites()[i].body.id==id)return i;
        throw std::invalid_argument("unknown controlled mech");
    }
    std::int32_t limit(unsigned i) const {return (bounds_.half_width-world_.sites()[i].half_extent[0])*256;}
    void validate() const {
        for(unsigned i=0;i<drives_.size();++i) {
            const auto& d=drives_[i];const auto& pos=world_.body_positions()[i];
            bool occupied=false;for(const auto& core:world_.ownership().cores)occupied|=core.body==world_.sites()[i].body.id;
            if((!occupied && d.speed) || d.pitch< -8192 || d.pitch>8192 || d.speed< -8*256 || d.speed>16*256 || d.boost_energy>40
                || pos[0]<-limit(i) || pos[0]>limit(i) || pos[2]<-limit(i) || pos[2]>limit(i)
                || pos[1]!=terrain_.surface_y(pos[0],pos[2])-world_.sites()[i].half_extent[1]*256)
                throw std::invalid_argument("invalid grounded mech state");
        }
        for(unsigned p=0;p<2;++p) {
            if(!connected_[p] && held_[p])throw std::invalid_argument("disconnected mech input is held");
            const auto& c=world_.cores()[p];
            if(world_.ownership().cores[p].enabled && world_.ownership().cores[p].health
                && (c[1]<-bounds_.height*256 || c[1]>terrain_.surface_y(c[0],c[2])-24*256))
                throw std::invalid_argument("mech core outside terrain/height bounds");
        }
    }
    std::array<DockWorldResult,2> advance(const std::array<AllRangeControls,2>& controls,
        const std::array<DockPoint,2>& endpoints,const std::array<std::uint32_t,2>& targets,const TrigTables& trig) {
        std::array<DockWorldInput,2> inputs{};std::array<int,2> driving{-1,-1};
        const std::array<std::uint32_t,2> old_bodies{world_.ownership().cores[0].body,world_.ownership().cores[1].body};
        for(unsigned p=0;p<2;++p) {
            const auto& input=controls[p];const auto& core=world_.ownership().cores[p];
            const bool edge=input.connected && connected_[p] && input.transform && !held_[p];
            held_[p]=input.connected && input.transform;connected_[p]=input.connected;
            inputs[p].action.connected=input.connected;
            if(edge){if(core.body)inputs[p].action.eject=true;else inputs[p].action.body=targets[p];}
            inputs[p].desired_position=endpoints[p];
            if(!core.body) {
                auto& to=inputs[p].desired_position;const auto& from=world_.cores()[p];
                to[0]=std::clamp(to[0],-(bounds_.half_width-24)*256,(bounds_.half_width-24)*256);
                to[2]=std::clamp(to[2],-(bounds_.half_width-24)*256,(bounds_.half_width-24)*256);
                const auto floor=terrain_.highest_surface({from[0],from[2]},{to[0],to[2]})-24*256;
                to[1]=std::clamp(to[1],-bounds_.height*256,floor);continue;
            }
            const auto i=index(core.body);
            if(!input.connected)drives_[i].speed=0;
            if(!input.connected || !core.health || !world_.ownership().bodies[i].health || inputs[p].action.eject)continue;
            driving[p]=static_cast<int>(i);auto& drive=drives_[i];AllRangePilot proxy;
            proxy.position=world_.body_positions()[i];proxy.position[1]=terrain_.surface_y(proxy.position[0],proxy.position[2])-24*256;
            proxy.yaw=drive.yaw;proxy.pitch=drive.pitch;proxy.speed=drive.speed;proxy.boost_energy=drive.boost_energy;proxy.vehicle=ArenaVehicle::walker;
            advance_ground_controls(proxy,input,trig,limit(i),terrain_);
            drive={proxy.yaw,proxy.pitch,proxy.speed,proxy.boost_energy};
            proxy.position[1]-=(world_.sites()[i].half_extent[1]-24)*256;
            for(unsigned a=0;a<3;++a)inputs[p].body_displacement[a]=proxy.position[a]-world_.body_positions()[i][a];
        }
        const auto result=world_.tick(inputs);
        for(unsigned p=0;p<2;++p) {
            if(driving[p]>=0 && result[p].clearance==DockClearance::blocked)drives_[driving[p]].speed=0;
            if(old_bodies[p] && result[p].ownership==DockingResult::ejected)drives_[index(old_bodies[p])].speed=0;
        }
        return result;
    }
};
}
