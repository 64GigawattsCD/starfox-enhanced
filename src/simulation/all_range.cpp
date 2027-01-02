#include "starfox/simulation/all_range.hpp"

#include <algorithm>
#include <stdexcept>

namespace starfox::simulation {
namespace {
constexpr std::int32_t unit = 256;
constexpr std::int32_t pitch_limit = 8192;
constexpr std::int32_t bank_limit = 4096;

std::int32_t approach(std::int32_t value, std::int32_t target,
                      std::int32_t step) noexcept {
    return value + std::clamp(target - value, -step, step);
}

// Round toward zero symmetrically, avoiding negative signed shifts and avoiding
// the 16-bit wraparound appropriate to native cartridge matrix arithmetic.
std::int32_t scale(std::int32_t value, std::int32_t q15) noexcept {
    return static_cast<std::int32_t>(std::int64_t{value} * q15 / 32768);
}

void ground_tick(AllRangePilot& pilot,const AllRangeControls& input,
                 const TrigTables& trig,std::int32_t limit,const ArenaTerrain& terrain) noexcept {
    const auto& profile=handling(pilot.ship);
    const auto yaw=std::clamp<int>(input.yaw,-1,1);
    const auto axis=std::clamp<int>(input.pitch,-1,1);
    pilot.bank=0;
    if(pilot.vehicle!=ArenaVehicle::walker) {
        pilot.speed=0;pilot.pitch=0;
        const bool landing=pilot.vehicle==ArenaVehicle::landing;
        const auto target=terrain.surface_y(pilot.position[0],pilot.position[2])+(landing?-24:-128)*unit;
        pilot.position[1]=approach(pilot.position[1],target,16*unit);
        if(pilot.position[1]==target) {
            pilot.vehicle=landing?ArenaVehicle::walker:ArenaVehicle::flight;
            if(!landing) pilot.speed=profile.minimum*unit;
        }
        if(pilot.boost_energy<40) ++pilot.boost_energy;
        return;
    }
    pilot.yaw=static_cast<std::uint16_t>(pilot.yaw+yaw*profile.walker_yaw);
    // Up/down walk forward/back. Holding brake plants the feet and aims the
    // weapon vertically instead; yaw continues turning the whole walker.
    auto target=-axis*profile.walk*unit;
    if(input.brake) {
        target=0;
        pilot.pitch=static_cast<std::int16_t>(std::clamp<int>(pilot.pitch+axis*256,-pitch_limit,pitch_limit));
    }
    if(input.boost && !input.brake && axis<0 && pilot.boost_energy>=2) {
        target=profile.sprint*unit;pilot.boost_energy-=2;
    } else if(pilot.boost_energy<40) ++pilot.boost_energy;
    pilot.speed=input.brake?0:approach(pilot.speed,target,2*unit);
    pilot.position[0]=std::clamp(pilot.position[0]+scale(pilot.speed,trig.sin_q15(pilot.yaw)),-limit,limit);
    pilot.position[2]=std::clamp(pilot.position[2]+scale(pilot.speed,trig.cos_q15(pilot.yaw)),-limit,limit);
    pilot.position[1]=terrain.surface_y(pilot.position[0],pilot.position[2])-24*unit;
}
}

void advance_ground_controls(AllRangePilot& pilot,const AllRangeControls& input,
    const TrigTables& trig,std::int32_t limit,const ArenaTerrain& terrain) {
    terrain.validate();const auto& profile=handling(pilot.ship);
    if(pilot.vehicle!=ArenaVehicle::walker || limit<unit || limit>8192*unit
        || pilot.position[0]<-limit || pilot.position[0]>limit || pilot.position[2]<-limit || pilot.position[2]>limit
        || pilot.position[1]!=terrain.surface_y(pilot.position[0],pilot.position[2])-24*unit
        || pilot.speed< -profile.walk*unit || pilot.speed>profile.sprint*unit
        || pilot.pitch< -pitch_limit || pilot.pitch>pitch_limit || pilot.bank || pilot.boost_energy>40)
        throw std::invalid_argument("invalid ground-control proxy");
    ground_tick(pilot,input.connected?input:AllRangeControls{},trig,limit,terrain);
}

AllRangeFlight::AllRangeFlight(unsigned players, AllRangeBounds bounds, ArenaTerrain terrain,ArenaInterior interior,ArenaShips ships)
    : players_(players), bounds_(bounds) {
    if (players < 1 || players > 2 || bounds.half_width < 64
        || bounds.half_width > 8192 || bounds.height < 256 || bounds.height > 8192)
        throw std::invalid_argument("all-range players or arena bounds out of range");
    for(unsigned p=0;p<2;++p){state_.pilots[p].ship=ships[p];state_.pilots[p].speed=handling(ships[p]).cruise*unit;}
    state_.pilots[0].position = {-32 * unit, -128 * unit, 0};
    state_.pilots[1].position = {32 * unit, -128 * unit, 0};
    state_.pilots[1].active = players == 2;
    state_.terrain=terrain;state_.interior=std::move(interior);
    for(auto& pilot:state_.pilots) pilot.position[1]+=terrain.surface_y(pilot.position[0],pilot.position[2]);
    restore(state_);
}

void AllRangeFlight::restore(const AllRangeState& state) {
    state.terrain.validate();state.interior.validate();
    const bool raised=!state.terrain.flat();
    if(raised && (bounds_.half_width!=ArenaTerrain::half_width
        || *std::max_element(state.terrain.elevations.begin(),state.terrain.elevations.end())+128>bounds_.height))
        throw std::invalid_argument("terrain requires default width and takeoff clearance below ceiling");
    for (unsigned index = 0; index < state.pilots.size(); ++index) {
        const auto& pilot = state.pilots[index];
        const auto& profile=handling(pilot.ship);
        const auto surface=state.terrain.surface_y(pilot.position[0],pilot.position[2]);
        if ((index >= players_ && pilot.active)
            || pilot.position[0] < -bounds_.half_width * unit
            || pilot.position[0] > bounds_.half_width * unit
            || pilot.position[2] < -bounds_.half_width * unit
            || pilot.position[2] > bounds_.half_width * unit
            || pilot.position[1] < -bounds_.height * unit || pilot.position[1] > (raised?surface-24*unit:0)
            || pilot.pitch < -pitch_limit || pilot.pitch > pitch_limit
            || pilot.bank < -bank_limit || pilot.bank > bank_limit
            || pilot.vehicle>ArenaVehicle::taking_off
            || (pilot.vehicle==ArenaVehicle::flight && (pilot.speed<profile.minimum*unit || pilot.speed>profile.maximum*unit))
            || (pilot.vehicle==ArenaVehicle::walker && (pilot.speed< -profile.walk*unit || pilot.speed>profile.sprint*unit
                || pilot.position[1]!=surface-24*unit || pilot.bank!=0))
            || ((pilot.vehicle==ArenaVehicle::landing || pilot.vehicle==ArenaVehicle::taking_off)
                && (pilot.speed!=0 || pilot.pitch!=0 || pilot.bank!=0))
            || pilot.boost_energy > 40)
            throw std::invalid_argument("invalid all-range pilot state");
    }
    for(const auto& pilot:state.pilots)if(pilot.active && !state.interior.solids.empty()) {
        const auto floor=state.terrain.surface_y(pilot.position[0],pilot.position[2])-24*unit;
        if(pilot.position[1]>floor || state.interior.sweep(pilot.position,pilot.position,body_half_extent,ArenaContactMode::enter))
            throw std::invalid_argument("interior pilot is embedded in geometry");
        if(pilot.vehicle==ArenaVehicle::landing || pilot.vehicle==ArenaVehicle::taking_off) {
            auto target=pilot.position;target[1]=state.terrain.surface_y(target[0],target[2])
                +(pilot.vehicle==ArenaVehicle::landing?-24:-128)*unit;
            if(state.interior.sweep(pilot.position,target,body_half_extent,ArenaContactMode::enter))
                throw std::invalid_argument("interior transformation path is obstructed");
        }
    }
    state_ = state;
    std::sort(state_.interior.solids.begin(),state_.interior.solids.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    for(unsigned p=0;p<2;++p) {
        motions_[p]={};motions_[p].position=state_.pilots[p].position;
        motions_[p].path[0]=motions_[p].position;motions_[p].path_size=1;
    }
}

void AllRangeFlight::tick(const std::array<AllRangeControls, 2>& controls,
                         const TrigTables& trig, bool paused) {
    if (paused) return;
    ++state_.ticks;
    for (unsigned index = 0; index < players_; ++index) {
        auto& pilot = state_.pilots[index];
        const auto motion_start=pilot.position;
        motions_[index]={};motions_[index].position=pilot.position;
        motions_[index].path[0]=pilot.position;motions_[index].path_size=1;
        if (!pilot.active) continue;
        const auto input = controls[index].connected ? controls[index] : AllRangeControls{};
        bool transform=input.transform && !pilot.transform_held;
        pilot.transform_held=input.transform;
        if(transform && !state_.interior.solids.empty()
            && (pilot.vehicle==ArenaVehicle::flight || pilot.vehicle==ArenaVehicle::walker)) {
            auto target=pilot.position;target[1]=state_.terrain.surface_y(target[0],target[2])
                +(pilot.vehicle==ArenaVehicle::flight?-24:-128)*unit;
            if(state_.interior.sweep(pilot.position,target,body_half_extent,ArenaContactMode::enter))transform=false;
        }
        if(transform && (pilot.vehicle==ArenaVehicle::flight || pilot.vehicle==ArenaVehicle::walker)) {
            pilot.vehicle=pilot.vehicle==ArenaVehicle::flight?ArenaVehicle::landing:ArenaVehicle::taking_off;
            pilot.speed=0;pilot.pitch=0;pilot.bank=0;
        }
        if(pilot.vehicle!=ArenaVehicle::flight) {
            ground_tick(pilot,input,trig,bounds_.half_width*unit,state_.terrain);
            resolve_motion(index,motion_start);
            continue;
        }
        const auto& profile=handling(pilot.ship);
        const auto start=pilot.position;
        const auto yaw = std::clamp<int>(input.yaw, -1, 1);
        const auto pitch = std::clamp<int>(input.pitch, -1, 1);
        pilot.yaw = static_cast<std::uint16_t>(pilot.yaw + yaw * profile.yaw);
        pilot.pitch = static_cast<std::int16_t>(pitch == 0
            ? approach(pilot.pitch, 0, profile.pitch)
            : std::clamp<std::int32_t>(pilot.pitch + pitch * profile.pitch, -pitch_limit, pitch_limit));
        pilot.bank = static_cast<std::int16_t>(approach(pilot.bank, -yaw * bank_limit, 512));
        auto target_speed = profile.cruise*unit;
        if (input.boost && !input.brake && pilot.boost_energy >= profile.boost_cost) {
            pilot.boost_energy -= profile.boost_cost;
            target_speed = profile.maximum*unit;
        } else {
            if (pilot.boost_energy < 40) ++pilot.boost_energy;
            if (input.brake && !input.boost) target_speed = profile.minimum*unit;
        }
        pilot.speed = approach(pilot.speed, target_speed, profile.acceleration * unit);
        const auto horizontal = scale(pilot.speed, trig.cos_q15(
            static_cast<std::uint16_t>(pilot.pitch)));
        pilot.position[0] += scale(horizontal, trig.sin_q15(pilot.yaw));
        pilot.position[1] += scale(pilot.speed, trig.sin_q15(
            static_cast<std::uint16_t>(pilot.pitch)));
        pilot.position[2] += scale(horizontal, trig.cos_q15(pilot.yaw));

        // Reflect the heading at each crossed wall, retaining the pilot's own
        // position and control state. No camera tether or partner teleport.
        const auto limit = bounds_.half_width * unit;
        if (pilot.position[0] < -limit || pilot.position[0] > limit) {
            pilot.position[0] = std::clamp(pilot.position[0], -limit, limit);
            pilot.yaw = static_cast<std::uint16_t>(-static_cast<int>(pilot.yaw));
        }
        if (pilot.position[2] < -limit || pilot.position[2] > limit) {
            pilot.position[2] = std::clamp(pilot.position[2], -limit, limit);
            pilot.yaw = static_cast<std::uint16_t>(32768 - static_cast<int>(pilot.yaw));
        }
        if(!state_.terrain.flat()) {
            const auto floor=state_.terrain.highest_surface({start[0],start[2]},
                {pilot.position[0],pilot.position[2]})-24*unit;
            if(pilot.position[1]>floor) {pilot.position[1]=floor;pilot.pitch=static_cast<std::int16_t>(-std::abs(pilot.pitch));}
            if(pilot.position[1]<-bounds_.height*unit) {pilot.position[1]=-bounds_.height*unit;pilot.pitch=static_cast<std::int16_t>(std::abs(pilot.pitch));}
        } else if (pilot.position[1] < -bounds_.height * unit || pilot.position[1] > 0) {
            pilot.position[1] = std::clamp(pilot.position[1], -bounds_.height * unit, 0);
            pilot.pitch = static_cast<std::int16_t>(-pilot.pitch);
        }
        resolve_motion(index,motion_start);
    }
}
void AllRangeFlight::resolve_motion(unsigned player,std::array<std::int32_t,3> from) {
    auto& pilot=state_.pilots[player];auto& motion=motions_[player];
    if(state_.interior.solids.empty()) {
        motion.position=pilot.position;motion.path[0]=pilot.position;motion.path_size=1;return;
    }
    motion=state_.interior.move(from,pilot.position,body_half_extent);
    auto endpoint=motion.position;
    auto floor=state_.terrain.surface_y(endpoint[0],endpoint[2])-24*unit;
    if(pilot.vehicle==ArenaVehicle::flight) {
        auto point=from;
        for(unsigned i=0;i<motion.path_size;++i) {
            floor=std::min(floor,state_.terrain.highest_surface({point[0],point[2]},
                {motion.path[i][0],motion.path[i][2]})-24*unit);
            point=motion.path[i];
        }
    }
    if(pilot.vehicle==ArenaVehicle::walker)endpoint[1]=floor;
    else endpoint[1]=std::min(endpoint[1],floor);
    if(endpoint!=motion.position) {
        const auto correction=state_.interior.move(motion.position,endpoint,body_half_extent);
        if(correction.position!=endpoint || motion.path_size>=motion.path.size()) {
            motion={};motion.position=from;motion.blocked[1]=true;
            motion.path[0]=from;motion.path_size=1;
        } else {
            motion.position=endpoint;motion.path[motion.path_size++]=endpoint;
        }
    }
    pilot.position=motion.position;
}
} // namespace starfox::simulation
