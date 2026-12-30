#include "starfox/simulation/arena_combat.hpp"
#include <algorithm>
#include <stdexcept>

namespace starfox::simulation {
namespace {
using Point=std::array<std::int32_t,3>;
constexpr int unit=256;
// Swept point/sphere contact, in Q8. Products fit int64 for the bounded arena
// and <=128-unit/tick shots. No floating-point result feeds gameplay.
bool touches(const Point& from,const Point& to,const Point& center,int radius) {
    std::int64_t length{},projection{};
    Point delta{};
    for(unsigned i=0;i<3;++i) {
        delta[i]=to[i]-from[i];
        length+=std::int64_t{delta[i]}*delta[i];
        projection+=std::int64_t{center[i]-from[i]}*delta[i];
    }
    projection=std::clamp<std::int64_t>(projection,0,length);
    std::int64_t distance{};
    for(unsigned i=0;i<3;++i) {
        const auto closest=from[i]+(length?std::int64_t{delta[i]}*projection/length:0);
        const auto difference=closest-center[i];distance+=difference*difference;
    }
    return distance<=std::int64_t{radius*unit}*(radius*unit);
}
std::uint64_t square_root(std::uint64_t value) {
    std::uint64_t root{},bit=std::uint64_t{1}<<62;
    while(bit>value) bit>>=2;
    while(bit) {if(value>=root+bit) {value-=root+bit;root=(root>>1)+bit;} else root>>=1;bit>>=2;}
    return root;
}
Point aim(const Point& origin,const Point& target,int speed) {
    Point delta{};std::uint64_t length{};
    for(unsigned i=0;i<3;++i) {delta[i]=target[i]-origin[i];length+=std::int64_t{delta[i]}*delta[i];}
    const auto divisor=std::max<std::uint64_t>(1,square_root(length));
    for(auto& value:delta) value=static_cast<std::int32_t>(std::int64_t{value}*speed*unit/static_cast<std::int64_t>(divisor));
    return delta;
}
}
std::array<std::int32_t,3> ArenaCombat::sentry_position(const ArenaTerrain& terrain) noexcept {
    auto point=boss_position;point[1]+=terrain.surface_y(point[0],point[2]);return point;
}
ArenaCombat::ArenaCombat(ArenaTerrain terrain) :flight_(2,{},terrain) {
    auto initial=flight_.state();
    initial.pilots[0].position={-48*unit,-256*unit,-1400*unit};
    initial.pilots[1].position={48*unit,-256*unit,-1400*unit};
    for(auto& pilot:initial.pilots)pilot.position[1]+=terrain.surface_y(pilot.position[0],pilot.position[2]);
    flight_.restore(initial);state_.flight=initial;
}
bool ArenaCombat::spawn(ArenaShot shot) {
    for(auto& slot:state_.shots) if(!slot.life) {slot=shot;return true;}
    return false;
}
void ArenaCombat::hurt(unsigned player,unsigned damage) {
    if(!state_.health[player] || state_.invulnerability[player]) return;
    const auto applied=std::min<unsigned>(state_.health[player],damage);
    state_.health[player]-=static_cast<std::uint16_t>(applied);
    state_.damage_received[player]+=applied;state_.invulnerability[player]=10;
    if(!state_.health[player]) {
        state_.flight.pilots[player].active=false;
        if(state_.reserves[player]) {--state_.reserves[player];state_.respawn[player]=60;}
    }
}
void ArenaCombat::restore(const ArenaCombatState& next) {
    if(!next.flight.interior.solids.empty())throw std::invalid_argument("interior combat adapter is not yet supported");
    auto replacement=flight_;replacement.restore(next.flight);
    if(next.boss_health>240 || next.boss_delay>20 || next.boss_target>1
        || (next.boss_health==0)!=(next.clear_tick!=0) || next.clear_tick>next.flight.ticks
        || (next.lost && next.clear_tick)) throw std::invalid_argument("invalid arena boss state");
    if(next.damage_dealt[0]>240 || next.damage_dealt[1]>240
        || next.damage_dealt[0]+next.damage_dealt[1]!=240U-next.boss_health
        || next.lost!=(!next.clear_tick && !next.health[0] && !next.health[1]
            && !next.respawn[0] && !next.respawn[1]))
        throw std::invalid_argument("inconsistent arena outcome or damage accounting");
    for(unsigned p=0;p<2;++p) {
        if(next.health[p]>100 || next.reserves[p]>2 || next.invulnerability[p]>10
            || next.respawn[p]>60 || next.fire_delay[p]>4
            || (next.health[p]>0)!=next.flight.pilots[p].active
            || (next.health[p] && next.respawn[p]) || next.damage_received[p]>300
            || next.shots_fired[p]>next.flight.ticks
            || (!next.health[p] && !next.respawn[p] && next.reserves[p]))
            throw std::invalid_argument("invalid arena pilot state");
    }
    for(const auto& shot:next.shots) {
        if(shot.owner>2 || shot.life>60 || ((next.clear_tick || next.lost) && shot.life))
            throw std::invalid_argument("invalid arena shot state");
        for(unsigned i=0;i<3;++i)
            if(shot.position[i]<-16384*unit || shot.position[i]>16384*unit
                || shot.velocity[i]<-128*unit || shot.velocity[i]>128*unit)
                throw std::invalid_argument("arena shot outside simulation bounds");
    }
    flight_=replacement;state_=next;
}
void ArenaCombat::tick(const std::array<AllRangeControls,2>& controls,
    const std::array<bool,2>& firing,const TrigTables& trig,bool paused) {
    if(paused) return;
    const auto previous=state_.flight;
    const auto boss=sentry_position(previous.terrain);
    const bool terrain=!previous.terrain.flat();
    flight_.tick(controls,trig);state_.flight=flight_.state();
    if(state_.clear_tick || state_.lost) return;
    for(unsigned p=0;p<2;++p) {
        if(state_.invulnerability[p]) --state_.invulnerability[p];
        if(state_.fire_delay[p]) --state_.fire_delay[p];
        if(state_.respawn[p] && --state_.respawn[p]==0) {
            auto& pilot=state_.flight.pilots[p];pilot=AllRangePilot{};
            pilot.position={p?192*unit:-192*unit,-256*unit,-1400*unit};
            pilot.position[1]+=state_.flight.terrain.surface_y(pilot.position[0],pilot.position[2]);
            state_.health[p]=100;state_.invulnerability[p]=10;
        }
        if(state_.health[p] && controls[p].connected && firing[p] && !state_.fire_delay[p]) {
            const auto& pilot=state_.flight.pilots[p];
            const auto pitch=static_cast<std::uint16_t>(pilot.pitch);
            const auto horizontal=std::int64_t{100*unit}*trig.cos_q15(pitch)/32768;
            Point velocity{static_cast<std::int32_t>(horizontal*trig.sin_q15(pilot.yaw)/32768),
                static_cast<std::int32_t>(std::int64_t{100*unit}*trig.sin_q15(pitch)/32768),
                static_cast<std::int32_t>(horizontal*trig.cos_q15(pilot.yaw)/32768)};
            if(spawn({pilot.position,velocity,40,static_cast<std::uint8_t>(p)})) {
                state_.fire_delay[p]=4;++state_.shots_fired[p];
            }
        }
    }
    if(state_.boss_delay) --state_.boss_delay;
    if(!state_.boss_delay) {
        auto target=state_.boss_target;state_.boss_target^=1;
        if(!state_.health[target]) target^=1;
        if(state_.health[target]) {
            const bool second_phase=state_.boss_health<=120;
            for(int spread=second_phase?-1:0;spread<=(second_phase?1:0);++spread) {
                auto point=state_.flight.pilots[target].position;point[0]+=spread*128*unit;
                spawn({boss,aim(boss,point,40),60,2});
            }
            state_.boss_delay=second_phase?12:20;
        }
    }
    for(auto& shot:state_.shots) if(shot.life) {
        const auto from=shot.position;
        for(unsigned i=0;i<3;++i) shot.position[i]+=shot.velocity[i];
        const auto ground=terrain?state_.flight.terrain.shot_contact(from,shot.position):std::nullopt;
        if(ground)shot.position=ground->position;
        --shot.life;
        if(shot.owner<2 && state_.boss_health && touches(from,shot.position,boss,120)) {
            const auto damage=std::min<unsigned>(10,state_.boss_health);
            state_.boss_health-=static_cast<std::uint16_t>(damage);
            state_.damage_dealt[shot.owner]+=damage;shot.life=0;
            if(!state_.boss_health) {state_.clear_tick=state_.flight.ticks;break;}
        } else if(shot.owner==2) {
            for(unsigned p=0;p<2;++p) if(state_.health[p]) {
                // Relative sweep includes the pilot's motion during this tick.
                Point relative_from{},relative_to{};
                for(unsigned i=0;i<3;++i) {
                    relative_from[i]=from[i]-(previous.pilots[p].active
                        ?previous.pilots[p].position[i]:state_.flight.pilots[p].position[i]);
                    const auto start=previous.pilots[p].active?previous.pilots[p].position[i]:state_.flight.pilots[p].position[i];
                    const auto finish=state_.flight.pilots[p].position[i];
                    const auto at_contact=ground?start+std::int64_t{finish-start}*ground->numerator/ground->denominator:finish;
                    relative_to[i]=shot.position[i]-static_cast<std::int32_t>(at_contact);
                }
                if(touches(relative_from,relative_to,{0,0,0},24)) {hurt(p,12);shot.life=0;break;}
            }
        }
        if(ground)shot.life=0;
        for(auto& coordinate:shot.position) if(coordinate<-16384*unit || coordinate>16384*unit) {
            shot.life=0;coordinate=std::clamp(coordinate,-16384*unit,16384*unit);
        }
    }
    if(state_.clear_tick) for(auto& shot:state_.shots) shot.life=0;
    else for(unsigned p=0;p<2;++p) if(state_.health[p]
        && touches(previous.pilots[p].position,state_.flight.pilots[p].position,boss,144)) hurt(p,20);
    state_.lost=!state_.clear_tick && !state_.health[0] && !state_.health[1]
        && !state_.respawn[0] && !state_.respawn[1];
    if(state_.lost) for(auto& shot:state_.shots) shot.life=0;
    flight_.restore(state_.flight);
}
} // namespace starfox::simulation
