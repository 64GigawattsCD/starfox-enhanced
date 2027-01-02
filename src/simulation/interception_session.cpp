#include "starfox/simulation/interception_session.hpp"
#include <algorithm>
#include <stdexcept>

namespace starfox::simulation {
namespace {
void require(bool condition,const char* message) {if(!condition)throw std::invalid_argument(message);}
}
InterceptionSession::InterceptionSession(InterceptionDefinition definition,std::vector<InterceptionMission> missions)
    : strategy_(std::move(definition)),missions_(std::move(missions)) {
    require(!missions_.empty() && missions_.size()<=64,"expected 1..64 interception missions");
    std::sort(missions_.begin(),missions_.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    unsigned previous=0;
    for(const auto& entry:missions_) {
        require(entry.id>previous,"duplicate/zero interception mission ID");previous=entry.id;
        // Validate every authored encounter before accepting the scenario.
        const ArenaCombat checked(entry.terrain,entry.interior,entry.program,strategy().definition.ships,strategy().definition.lock_on);
    }
    for(const auto& threat:strategy().definition.threats)static_cast<void>(mission(threat.id));
}
const InterceptionMission& InterceptionSession::mission(std::uint16_t id) const {
    const auto& threats=strategy().definition.threats;
    const auto threat=std::find_if(threats.begin(),threats.end(),[&](const auto& value){return value.id==id;});
    require(threat!=threats.end(),"unknown interception threat");
    const auto entry=std::find_if(missions_.begin(),missions_.end(),[&](const auto& value){return value.id==threat->mission;});
    require(entry!=missions_.end(),"interception threat references missing mission");return *entry;
}
std::optional<InterceptionEvent> InterceptionSession::tick(const std::array<AllRangeControls,2>& controls,
    const std::array<bool,2>& firing,const TrigTables& trig,bool paused) {
    if(paused || strategy().won || strategy().lost)return std::nullopt;
    strategy_.tick();
    const bool entered=strategy().engaged && !arena_;
    if(entered) {
        const auto& entry=mission(strategy().engaged);
        arena_.emplace(entry.terrain,entry.interior,entry.program,active_ships(strategy()),strategy().definition.lock_on);
    }
    auto event=[&](InterceptionOutcome outcome) {
        InterceptionEvent result;result.outcome=outcome;result.threat=strategy().engaged;
        if(result.threat)result.mission=mission(result.threat).id;
        if(arena_) {result.encounter_ticks=arena_->state().flight.ticks;result.damage=arena_->state().damage_dealt;result.health=arena_->state().health;}
        return result;
    };
    // Strategic loss takes priority over combat on this fixed tick. Retain the
    // frozen active encounter for defeat presentation and checkpoint ownership.
    if(strategy().lost)return event(InterceptionOutcome::home_lost);
    if(entered)return std::nullopt; // First combat tick follows contact.
    if(arena_) {
        arena_->tick(controls,firing,trig);
        if(arena_->state().clear_tick || arena_->state().lost) {
            const bool victory=arena_->state().clear_tick!=0;
            const auto result=event(victory?InterceptionOutcome::cleared:InterceptionOutcome::defeated);
            require(strategy_.resolve(victory),"encounter result has no strategic owner");
            arena_.reset();return result;
        }
    }
    return std::nullopt;
}
InterceptionSessionState InterceptionSession::snapshot() const {
    return {missions_,strategy(),arena_?std::optional{arena_->state()}:std::nullopt};
}
void InterceptionSession::restore(const InterceptionSessionState& state) {
    require(state.missions==missions_,"interception checkpoint encounter definitions changed");
    auto strategy=strategy_;strategy.restore(state.strategy);
    require(bool(state.arena)==bool(state.strategy.engaged),"strategy and arena ownership disagree");
    std::optional<ArenaCombat> arena;
    if(state.arena) {
        require(state.arena->lock_on==state.strategy.definition.lock_on,"interception checkpoint changed targeting rules");
        const auto ships=active_ships(state.strategy);
        for(unsigned p=0;p<2;++p)require(state.arena->flight.pilots[p].ship==ships[p],"interception checkpoint changed active crew ship classes");
        const auto& entry=mission(state.strategy.engaged);
        require(state.arena->flight.terrain==entry.terrain && state.arena->flight.interior==entry.interior
            && state.arena->boss_program==entry.program,"checkpoint changed authored encounter layout/program");
        require(!state.arena->clear_tick && !state.arena->lost && state.arena->flight.ticks<=state.strategy.ticks,
            "checkpoint contains unresolved terminal encounter or invalid clock");
        arena.emplace(entry.terrain,entry.interior,entry.program);arena->restore(*state.arena);
    }
    strategy_=std::move(strategy);arena_=std::move(arena);
}
}
