#pragma once
#include "starfox/simulation/submarine_motion.hpp"
#include "starfox/simulation/submarine_transfers.hpp"

namespace starfox::simulation {
struct SubmarineSpawn {
    DockBodyDefinition body;
    WaterPoint position{}; // Q8 hull center.
    bool operator==(const SubmarineSpawn&) const = default;
};
// Persistent submerged bodies. Lower-layer owners drive their own hull; empty,
// wrecked and transferring bodies stay parked. Resolution order is stable ID.
class SubmarineFleet {
public:
    SubmarineFleet(std::vector<SubmarineSpawn> spawns,SubmarineWaterBounds bounds={},ArenaInterior interior={})
        :spawns_(std::move(spawns)) {
        if(spawns_.empty() || spawns_.size()>32)throw std::invalid_argument("invalid submarine fleet size");
        std::sort(spawns_.begin(),spawns_.end(),[](const auto& a,const auto& b){return a.body.id<b.body.id;});
        std::vector<DockBodyDefinition> definitions;
        for(const auto& spawn:spawns_) {
            if(spawn.body.kind!=DockBodyKind::submarine)throw std::invalid_argument("fleet contains non-submarine body");
            definitions.push_back(spawn.body);hulls_.emplace_back(spawn.position,bounds,interior);
        }
        DockableVehicles checked(definitions);validate_separation();
    }
    const SubmarineMotionState& body(std::uint32_t id) const {return hulls_.at(index(id)).state();}
    WaterPoint socket_offset(std::uint32_t id) const {
        const auto i=index(id);auto delta=hulls_[i].state().position;
        for(unsigned k=0;k<3;++k)delta[k]-=spawns_[i].position[k];return delta;
    }
    std::uint64_t ticks() const noexcept {return ticks_;}
    void tick(const SubmarineTransfers& docking,const std::array<SubmarineControls,2>& input,
        const TrigTables& trig,bool paused=false) {
        if(paused)return;
        const auto& ownership=docking.ownership();
        if(ownership.layout.size()!=spawns_.size())throw std::invalid_argument("fleet ownership layout differs");
        for(unsigned i=0;i<spawns_.size();++i)if(ownership.layout[i]!=spawns_[i].body)
            throw std::invalid_argument("fleet ownership layout differs");
        if(ticks_==UINT64_MAX)throw std::overflow_error("submarine fleet tick overflow");
        auto next=*this;
        for(unsigned i=0;i<hulls_.size();++i) {
            unsigned owner=2;
            for(unsigned p=0;p<2;++p)if(ownership.cores[p].body==spawns_[i].body.id && docking.layer(p)==WaterLayer::lower)owner=p;
            const bool parked=owner==2 || !ownership.bodies[i].health;
            auto& hull=next.hulls_[i];const auto from=hull.state().position;
            hull.tick(parked?SubmarineControls{}:input[owner],trig,false,parked);
            if(!parked)next.resolve(i,from);
        }
        ++next.ticks_;next.validate_separation();*this=std::move(next);
    }
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;out(std::uint32_t{0x31544253},std::uint8_t(spawns_.size()),ticks_);
        for(unsigned i=0;i<spawns_.size();++i) {
            const auto& s=spawns_[i];out(s.body.id,s.body.kind,s.body.maximum_health,s.position,hulls_[i].save_state());
        }
        return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>65536)throw std::invalid_argument("oversized submarine fleet state");
        state::Reader in{bytes};std::uint32_t version{};std::uint8_t count{};auto next=*this;
        in(version,count,next.ticks_);
        if(version!=0x31544253 || count!=spawns_.size())throw std::invalid_argument("incompatible submarine fleet state");
        for(unsigned i=0;i<count;++i) {
            SubmarineSpawn saved;std::vector<std::uint8_t> motion;
            in(saved.body.id,saved.body.kind,saved.body.maximum_health,saved.position,motion);
            if(saved!=spawns_[i])throw std::invalid_argument("submarine fleet spawn layout differs");
            next.hulls_[i].load_state(motion);
            if(next.hulls_[i].state().ticks!=next.ticks_)throw std::invalid_argument("inconsistent submarine fleet clocks");
        }
        in.finish();next.validate_separation();*this=std::move(next);
    }
private:
    std::vector<SubmarineSpawn> spawns_;std::vector<SubmarineMotion> hulls_;std::uint64_t ticks_{};
    unsigned index(std::uint32_t id) const {
        for(unsigned i=0;i<spawns_.size();++i)if(spawns_[i].body.id==id)return i;
        throw std::invalid_argument("unknown submarine fleet body");
    }
    void validate_separation() const {
        for(unsigned i=0;i<hulls_.size();++i)for(unsigned j=i+1;j<hulls_.size();++j) {
            bool overlap=true;
            for(unsigned k=0;k<3;++k)if(std::abs(std::int64_t(hulls_[i].state().position[k])-hulls_[j].state().position[k])
                >=2*SubmarineMotion::half_extent[k])overlap=false;
            if(overlap)throw std::invalid_argument("overlapping submarine bodies");
        }
    }
    void resolve(unsigned moving,WaterPoint from) {
        const ArenaInterior obstacle{{{1,{-64,-48,-64},{64,48,64}}}};
        const auto path=hulls_[moving].motion();
        for(unsigned leg=0;leg<path.path_size;++leg) {
            const auto to=path.path[leg];std::optional<ArenaSolidContact> nearest;WaterPoint contact{};
            for(unsigned other=0;other<hulls_.size();++other)if(other!=moving) {
                const auto center=hulls_[other].state().position;auto local_from=from,local_to=to;
                for(unsigned k=0;k<3;++k){local_from[k]-=center[k];local_to[k]-=center[k];}
                const auto hit=obstacle.sweep(local_from,local_to,SubmarineMotion::half_extent,ArenaContactMode::enter);
                if(hit && (!nearest || hit->numerator*nearest->denominator<nearest->numerator*hit->denominator)) {
                    nearest=hit;contact=hit->position;for(unsigned k=0;k<3;++k)contact[k]+=center[k];
                }
            }
            if(nearest) {
                auto stopped=hulls_[moving].state();stopped.position=contact;stopped.speed=stopped.vertical_speed=0;
                hulls_[moving].restore(stopped);return;
            }
            from=to;
        }
    }
};
}
