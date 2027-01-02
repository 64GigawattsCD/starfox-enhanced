#pragma once
#include "starfox/simulation/dockable_world.hpp"
#include "starfox/simulation/all_range.hpp"

namespace starfox::simulation {
struct TankControls {
    std::int8_t throttle{},steering{},turret{},elevation{};
    bool boost{},brake{},transform{},connected{true};
};
struct DockTankDrive {
    std::uint16_t hull_yaw{},turret_yaw{},left_track{},right_track{};
    std::int16_t gun_pitch{};
    std::int32_t speed{};
    std::uint8_t boost_energy{40};
    bool operator==(const DockTankDrive&) const = default;
};
// Level chassis support over its whole conservative square footprint. Include
// interior grid vertices as well as rectangle edges, so a ridge under the hull
// cannot be missed by sampling only the centre or four corners.
inline std::int32_t tank_support_y(const ArenaTerrain& terrain,DockPoint position,DockPoint extent) {
    if(terrain.flat())return 0;
    const int x0=position[0]-extent[0]*256,x1=position[0]+extent[0]*256;
    const int z0=position[2]-extent[2]*256,z1=position[2]+extent[2]*256;
    auto y=std::min({terrain.highest_surface({x0,z0},{x1,z0}),terrain.highest_surface({x1,z0},{x1,z1}),
        terrain.highest_surface({x1,z1},{x0,z1}),terrain.highest_surface({x0,z1},{x0,z0})});
    for(int z=-4096;z<=4096;z+=1024)for(int x=-4096;x<=4096;x+=1024)
        if(x*256>=x0 && x*256<=x1 && z*256>=z0 && z*256<=z1)y=std::min(y,terrain.surface_y(x*256,z*256));
    return y;
}
// A tank-specific source-tick controller. The square hull is a conservative
// rotation envelope, not a walker proxy. Combat/render/input adapters consume
// the independent hull and turret headings; no presentation time enters here.
class DockableTanks {
public:
    DockableTanks(DockableWorld world,ArenaTerrain terrain={},AllRangeBounds bounds={})
        :world_(std::move(world)),terrain_(terrain),bounds_(bounds),drives_(world_.sites().size()) {
        terrain_.validate();
        if(bounds.half_width<256 || bounds.half_width>8000 || bounds.height<256 || bounds.height>8192
            || (!terrain.flat() && bounds.half_width!=ArenaTerrain::half_width))throw std::invalid_argument("invalid tank bounds");
        for(const auto& s:world_.sites())
            if(s.body.kind!=DockBodyKind::tank || s.half_extent[0]!=s.half_extent[2]
                || s.socket_offset[0] || s.socket_offset[2] || s.egress_offset[0] || s.egress_offset[2]
                || s.socket_offset[1]>-s.half_extent[1] || s.egress_offset[1]>s.socket_offset[1]-24
                || *std::max_element(terrain_.elevations.begin(),terrain_.elevations.end())+s.half_extent[1]-s.egress_offset[1]>bounds.height)
                throw std::invalid_argument("tank needs a square rotation envelope and upright central bay");
        validate();
    }
    const DockableWorld& world() const noexcept {return world_;}
    const std::vector<DockTankDrive>& drives() const noexcept {return drives_;}
    void damage_body(std::uint32_t id,unsigned damage) {
        world_.damage_body(id,damage);const auto i=index(id);if(!world_.ownership().bodies[i].health)drives_[i].speed=0;
    }
    void damage_core(unsigned p,unsigned damage) {
        if(p>=2)throw std::invalid_argument("invalid tank pilot");
        const auto body=world_.ownership().cores[p].body;world_.damage_core(p,damage);
        if(body && !world_.ownership().cores[p].body)drives_[index(body)].speed=0;
    }
    bool revive_core(unsigned p,DockPoint at) {
        auto next=*this;if(!next.world_.revive_core(p,at))return false;
        next.validate();*this=std::move(next);return true;
    }
    std::array<DockWorldResult,2> tick(const std::array<TankControls,2>& controls,
        const std::array<DockPoint,2>& endpoints,const std::array<std::uint32_t,2>& targets,
        const TrigTables& trig,bool paused=false) {
        if(paused)return {};
        auto next=*this;const auto result=next.advance(controls,endpoints,targets,trig);
        next.validate();*this=std::move(next);return result;
    }
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;out(std::uint32_t{0x314b4e54},std::uint32_t{1},bounds_.half_width,bounds_.height,terrain_.elevations,world_.save_state());
        for(const auto& d:drives_)out(d.hull_yaw,d.turret_yaw,d.left_track,d.right_track,d.gun_pitch,d.speed,d.boost_energy);
        out(held_,connected_);return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>16384)throw std::runtime_error("oversized tank save");
        state::Reader in{bytes};std::uint32_t magic{},version{};AllRangeBounds bounds;ArenaTerrain terrain;
        in(magic,version,bounds.half_width,bounds.height,terrain.elevations);
        if(magic!=0x314b4e54 || version!=1 || bounds.half_width!=bounds_.half_width || bounds.height!=bounds_.height || terrain!=terrain_)
            throw std::runtime_error("tank save terrain/bounds changed");
        auto next=*this;std::vector<std::uint8_t> world;in(world);next.world_.load_state(world);
        for(auto& d:next.drives_)in(d.hull_yaw,d.turret_yaw,d.left_track,d.right_track,d.gun_pitch,d.speed,d.boost_energy);
        in(next.held_,next.connected_);in.finish();next.validate();*this=std::move(next);
    }
private:
    DockableWorld world_;ArenaTerrain terrain_;AllRangeBounds bounds_;std::vector<DockTankDrive> drives_;
    std::array<bool,2> held_{},connected_{true,true};
    unsigned index(std::uint32_t id) const {
        for(unsigned i=0;i<world_.sites().size();++i)if(world_.sites()[i].body.id==id)return i;
        throw std::invalid_argument("unknown tank body");
    }
    void validate() const {
        for(unsigned i=0;i<drives_.size();++i) {
            const auto& d=drives_[i];const auto& site=world_.sites()[i];const auto& pos=world_.body_positions()[i];
            const auto limit=(bounds_.half_width-site.half_extent[0])*256;
            bool occupied=false;for(const auto& core:world_.ownership().cores)occupied|=core.body==site.body.id;
            if(((!occupied || !world_.ownership().bodies[i].health) && d.speed) || d.speed< -8*256 || d.speed>24*256
                || d.gun_pitch< -8192 || d.gun_pitch>4096 || d.boost_energy>40
                || std::abs(pos[0])>limit || std::abs(pos[2])>limit
                || pos[1]!=tank_support_y(terrain_,pos,site.half_extent)-site.half_extent[1]*256)
                throw std::invalid_argument("invalid tracked tank state");
        }
        for(unsigned p=0;p<2;++p) {
            if(!connected_[p] && held_[p])throw std::invalid_argument("disconnected tank input held");
            const auto& core=world_.ownership().cores[p];const auto at=world_.cores()[p];
            if(core.enabled && core.health && (at[1]<-bounds_.height*256 || at[1]>terrain_.surface_y(at[0],at[2])-24*256))
                throw std::invalid_argument("tank core outside flight height");
        }
    }
    std::array<DockWorldResult,2> advance(const std::array<TankControls,2>& controls,
        const std::array<DockPoint,2>& endpoints,const std::array<std::uint32_t,2>& targets,const TrigTables& trig) {
        std::array<DockWorldInput,2> requests{};std::array<int,2> driving{-1,-1},turns{};
        const auto ownership=world_.ownership();const auto previous_positions=world_.body_positions();
        for(unsigned p=0;p<2;++p) {
            const auto& input=controls[p];const auto& core=ownership.cores[p];
            const bool edge=input.connected && connected_[p] && input.transform && !held_[p];
            held_[p]=input.connected && input.transform;connected_[p]=input.connected;
            auto& request=requests[p];request.action.connected=input.connected;request.desired_position=endpoints[p];
            if(edge){if(core.body)request.action.eject=true;else request.action.body=targets[p];}
            if(!core.body) {
                auto& to=request.desired_position;const auto from=world_.cores()[p];
                to[0]=std::clamp(to[0],-(bounds_.half_width-24)*256,(bounds_.half_width-24)*256);
                to[2]=std::clamp(to[2],-(bounds_.half_width-24)*256,(bounds_.half_width-24)*256);
                to[1]=std::clamp(to[1],-bounds_.height*256,terrain_.highest_surface({from[0],from[2]},{to[0],to[2]})-24*256);
                continue;
            }
            const auto i=index(core.body);auto& drive=drives_[i];
            if(!input.connected || !core.health || !ownership.bodies[i].health){drive.speed=0;continue;}
            if(request.action.eject)continue;
            driving[p]=static_cast<int>(i);
            const int throttle=std::clamp<int>(input.throttle,-1,1),steer=std::clamp<int>(input.steering,-1,1);
            const bool boosting=throttle>0 && input.boost && !input.brake && drive.boost_energy>=2;
            if(boosting)drive.boost_energy-=2;else if(drive.boost_energy<40)++drive.boost_energy;
            const int target=input.brake?0:throttle*(throttle<0?8:boosting?24:16)*256;
            const int acceleration=input.brake?4*256:throttle?256:128;
            drive.speed+=std::clamp(target-drive.speed,-acceleration,acceleration);
            const int turn=steer*(std::abs(drive.speed)>12*256?256:drive.speed?512:768);
            turns[p]=turn;drive.hull_yaw=static_cast<std::uint16_t>(drive.hull_yaw+turn);
            drive.turret_yaw=static_cast<std::uint16_t>(drive.turret_yaw+std::clamp<int>(input.turret,-1,1)*1024);
            drive.gun_pitch=static_cast<std::int16_t>(std::clamp<int>(drive.gun_pitch+std::clamp<int>(input.elevation,-1,1)*384,-8192,4096));
            const auto& site=world_.sites()[i];const auto from=world_.body_positions()[i];auto to=from;
            const auto limit=(bounds_.half_width-site.half_extent[0])*256;
            to[0]=std::clamp(from[0]+static_cast<int>(std::int64_t{drive.speed}*trig.sin_q15(drive.hull_yaw)/32768),-limit,limit);
            to[2]=std::clamp(from[2]+static_cast<int>(std::int64_t{drive.speed}*trig.cos_q15(drive.hull_yaw)/32768),-limit,limit);
            to[1]=tank_support_y(terrain_,to,site.half_extent)-site.half_extent[1]*256;
            // Restrict climb/drop to eight units per source tick. A tank cannot
            // teleport up a ledge merely because its destination is grounded.
            if(std::abs(to[1]-from[1])>8*256){to=from;drive.speed=0;}
            if(to[0]==from[0] && to[2]==from[2])drive.speed=0;
            for(unsigned a=0;a<3;++a)request.body_displacement[a]=to[a]-from[a];
        }
        const auto result=world_.tick(requests);
        for(unsigned p=0;p<2;++p) {
            if(driving[p]>=0) {
                auto& drive=drives_[driving[p]];
                if(result[p].clearance==DockClearance::blocked)drive.speed=0;
                const auto& from=previous_positions[driving[p]];const auto& to=world_.body_positions()[driving[p]];
                const auto travel=static_cast<int>((std::int64_t{to[0]-from[0]}*trig.sin_q15(drive.hull_yaw)
                    +std::int64_t{to[2]-from[2]}*trig.cos_q15(drive.hull_yaw))/32768);
                drive.left_track=static_cast<std::uint16_t>(drive.left_track+travel+turns[p]);
                drive.right_track=static_cast<std::uint16_t>(drive.right_track+travel-turns[p]);
            }
            if(ownership.cores[p].body && result[p].ownership==DockingResult::ejected)drives_[index(ownership.cores[p].body)].speed=0;
        }
        return result;
    }
};
} // namespace starfox::simulation
