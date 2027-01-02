#include "starfox/simulation/interception.hpp"
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <stdexcept>

namespace starfox::simulation {
namespace {
void require(bool value,const char* message) {if(!value)throw std::invalid_argument(message);}
bool bounded(StrategyPoint point) {return std::all_of(point.begin(),point.end(),[](auto v){return v>=-4096 && v<=4096;});}
std::int32_t distance(StrategyPoint a,StrategyPoint b) {return std::max(std::abs(a[0]-b[0]),std::abs(a[1]-b[1]));}
StrategyPoint advance(StrategyPoint from,StrategyPoint to,unsigned speed) {
    const auto span=distance(from,to);
    if(span<=static_cast<int>(speed))return to;
    for(unsigned axis=0;axis<2;++axis)from[axis]+=static_cast<std::int32_t>((std::int64_t(to[axis]-from[axis])*speed)/span);
    return from;
}
bool resolved(ThreatStatus status) {return status==ThreatStatus::destroyed || status==ThreatStatus::impacted;}
}
Interception::Interception(InterceptionDefinition definition) {
    for(const auto ship:definition.ships)static_cast<void>(handling(ship));
    if(definition.crew) {
        for(const auto ship:definition.crew->reserves)static_cast<void>(handling(ship));
        const auto& names=definition.crew->names;
        for(unsigned i=0;i<names.size();++i) {
            const auto& name=names[i];
            require(!name.empty() && name.size()<=12 && name.front()!=' ' && name.back()!=' '
                && std::all_of(name.begin(),name.end(),[](char c){return (c>='A' && c<='Z') || (c>='0' && c<='9') || c==' ' || c=='-';}),"invalid crew name");
            for(unsigned j=0;j<i;++j)require(name!=names[j],"duplicate crew name");
        }
    }
    require(bounded(definition.home) && bounded(definition.fleet_start),"strategy positions out of bounds");
    require(definition.home_health>=1 && definition.home_health<=1000,"invalid home health");
    require(definition.fleet_speed>=1 && definition.fleet_speed<=64,"invalid fleet speed");
    require(definition.contact_radius>=1 && definition.contact_radius<=128,"invalid contact radius");
    require(!definition.threats.empty() && definition.threats.size()<=64,"expected 1..64 threats");
    std::sort(definition.threats.begin(),definition.threats.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    std::uint16_t previous=0;
    for(const auto& threat:definition.threats) {
        require(threat.id>previous && threat.mission>0,"duplicate/zero threat ID or missing encounter");previous=threat.id;
        require(bounded(threat.start) && threat.start!=definition.home,"invalid threat origin");
        require(threat.launch_tick<=1000000 && threat.speed>=1 && threat.speed<=64 && threat.damage>=1 && threat.damage<=1000,"invalid threat timing or damage");
        state_.contacts.push_back({threat.start,ThreatStatus::dormant});
    }
    state_.fleet=definition.fleet_start;state_.home_health=definition.home_health;
    state_.definition=std::move(definition);
}
bool Interception::select(std::uint16_t id) {
    if(state_.won || state_.lost || state_.engaged)return false;
    if(id && !std::any_of(state_.definition.threats.begin(),state_.definition.threats.end(),[&](const auto& threat){
        const auto index=&threat-state_.definition.threats.data();
        return threat.id==id && state_.contacts[index].status==ThreatStatus::approaching;
    }))return false;
    state_.selected=id;return true;
}
bool Interception::switch_wingman(unsigned player) {
    if(player>=2 || !state_.definition.crew || state_.engaged || state_.won || state_.lost)return false;
    state_.reserve_selected[player]=!state_.reserve_selected[player];return true;
}
void Interception::finish() {
    state_.lost=state_.home_health==0;
    state_.won=!state_.lost && std::all_of(state_.contacts.begin(),state_.contacts.end(),[](const auto& contact){return resolved(contact.status);});
    if(state_.lost || state_.won)state_.selected=0;
}
bool Interception::resolve(bool victory) {
    if(!state_.engaged || state_.lost || state_.won)return false;
    for(std::size_t i=0;i<state_.contacts.size();++i)if(state_.definition.threats[i].id==state_.engaged) {
        state_.contacts[i].status=victory?ThreatStatus::destroyed:ThreatStatus::approaching;
        break;
    }
    state_.engaged=state_.selected=0;state_.retreat_ticks=victory?0:30;
    finish();return true;
}
void Interception::tick(bool paused) {
    if(paused || state_.won || state_.lost)return;
    if(state_.ticks==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("strategy tick overflow");
    ++state_.ticks;
    const bool retreating=state_.retreat_ticks>0;
    if(retreating)--state_.retreat_ticks;
    for(std::size_t i=0;i<state_.contacts.size();++i) {
        auto& contact=state_.contacts[i];const auto& threat=state_.definition.threats[i];
        if(contact.status==ThreatStatus::dormant && threat.launch_tick<=state_.ticks)contact.status=ThreatStatus::approaching;
        if(contact.status==ThreatStatus::approaching)contact.position=advance(contact.position,state_.definition.home,threat.speed);
    }
    if(state_.selected && !state_.engaged && !retreating) {
        for(std::size_t i=0;i<state_.contacts.size();++i)if(state_.definition.threats[i].id==state_.selected) {
            auto& contact=state_.contacts[i];
            state_.fleet=advance(state_.fleet,contact.position,state_.definition.fleet_speed);
            if(distance(state_.fleet,contact.position)<=state_.definition.contact_radius) {
                contact.status=ThreatStatus::engaged;state_.engaged=state_.selected;
            }
        }
    }
    // Contact wins a simultaneous arrival. Non-engaged threats strike home;
    // all impacts this tick are applied before terminal state is evaluated.
    for(std::size_t i=0;i<state_.contacts.size();++i) {
        auto& contact=state_.contacts[i];const auto& threat=state_.definition.threats[i];
        if(contact.status==ThreatStatus::approaching && contact.position==state_.definition.home) {
            contact.status=ThreatStatus::impacted;
            state_.home_health=static_cast<std::uint16_t>(std::max(0,int(state_.home_health)-int(threat.damage)));
            if(state_.selected==threat.id)state_.selected=0;
        }
    }
    finish();
}
void Interception::restore(const InterceptionState& candidate) {
    require(candidate.definition==state_.definition,"strategy checkpoint belongs to another scenario");
    require(candidate.definition.crew || candidate.reserve_selected==std::array<bool,2>{},"undeclared reserve selection");
    require(candidate.contacts.size()==state_.contacts.size() && bounded(candidate.fleet),"invalid strategy checkpoint shape");
    require(candidate.home_health<=state_.definition.home_health && candidate.retreat_ticks<=30,"invalid strategy health/retreat");
    unsigned engaged=0;bool selected=candidate.selected==0;unsigned damage=0;
    for(std::size_t i=0;i<candidate.contacts.size();++i) {
        const auto& contact=candidate.contacts[i];const auto& threat=state_.definition.threats[i];
        require(bounded(contact.position) && contact.status<=ThreatStatus::impacted,"invalid strategic contact");
        if(contact.status==ThreatStatus::dormant)require(contact.position==threat.start && (!candidate.ticks || threat.launch_tick>candidate.ticks),"invalid dormant threat");
        else require(candidate.ticks>0 && threat.launch_tick<=candidate.ticks,"threat active before launch");
        if(contact.status==ThreatStatus::engaged) {++engaged;require(candidate.engaged==threat.id &&
            (candidate.selected==threat.id || (candidate.lost && !candidate.selected)),"engagement ID mismatch");}
        if(candidate.selected==threat.id)selected=contact.status==ThreatStatus::approaching || contact.status==ThreatStatus::engaged;
        if(contact.status==ThreatStatus::impacted) {require(contact.position==state_.definition.home,"impact away from home");damage+=threat.damage;}
    }
    require(selected && engaged==(candidate.engaged?1U:0U) && (!engaged || !candidate.retreat_ticks),"invalid strategic selection");
    require(candidate.home_health==std::max(0,int(state_.definition.home_health)-int(damage)),"home damage does not match impacts");
    const bool won=candidate.home_health>0 && std::all_of(candidate.contacts.begin(),candidate.contacts.end(),[](const auto& c){return resolved(c.status);});
    require(candidate.won==won && candidate.lost==(candidate.home_health==0),"invalid strategy outcome");
    require(!(candidate.won || candidate.lost) || !candidate.selected,"terminal strategy still travelling");
    state_=candidate;
}
}
