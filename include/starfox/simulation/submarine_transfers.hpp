#pragma once
#include "starfox/simulation/water_transfer.hpp"
#include "starfox/simulation/dockable_vehicles.hpp"

namespace starfox::simulation {
enum class WaterLayer {upper,lower,sealed,dead};
struct SubmarineTransferRequest {
    WaterTransferRequest path;
    bool activate{};
    bool connected{true};
};
struct SubmarineTransferResult {
    WaterTransferResult transfer{};
    DockingResult ownership{};
    bool recovery_required{};
    std::optional<WaterPoint> arrival;
};
// Ownership/layer adapter only. The stage supplies authoritative current Q8
// positions and progress-matched corridors. It applies returned arrival points
// to its movement state; no submarine/air movement runs while layer()==sealed.
class SubmarineTransfers {
public:
    SubmarineTransfers(std::vector<DockBodyDefinition> bodies,std::vector<WaterTransferLane> lanes,
        ArenaInterior interior,int surface,unsigned players=2)
        :ownership_(std::move(bodies),players),transfers_(std::move(lanes),std::move(interior),surface) {
        for(const auto& body:ownership_.state().layout) {
            if(body.kind!=DockBodyKind::submarine)throw std::invalid_argument("non-submarine water body");
            if(std::none_of(transfers_.lanes().begin(),transfers_.lanes().end(),[&](const auto& lane){return lane.body==body.id;}))
                throw std::invalid_argument("submarine has no recovery lane");
        }
        for(const auto& lane:transfers_.lanes())body_health(lane.body);
    }
    const DockingState& ownership() const noexcept {return ownership_.state();}
    const SealedCoreTransfers& transfers() const noexcept {return transfers_;}
    WaterLayer layer(unsigned pilot) const {
        const auto& core=ownership_.state().cores.at(pilot);
        if(!core.enabled || !core.health)return WaterLayer::dead;
        if(transfers_.state()[pilot].lane)return WaterLayer::sealed;
        return core.body?WaterLayer::lower:WaterLayer::upper;
    }
    std::array<SubmarineTransferResult,2> tick(const std::array<SubmarineTransferRequest,2>& requests={},bool paused=false) {
        if(paused)return {};
        auto next=*this;auto result=next.advance(requests);*this=std::move(next);return result;
    }
    void damage_body(std::uint32_t id,unsigned damage) {
        ownership_.damage_body(id,damage);
        if(!body_health(id))for(unsigned p=0;p<2;++p)
            if(ownership_.state().cores[p].body==id)transfers_.return_to_air(p);
    }
    void damage_core(unsigned pilot,unsigned damage) {
        ownership_.damage_core(pilot,damage);
        if(!ownership_.state().cores[pilot].health)transfers_.discard_dead_core(pilot);
    }
    std::vector<std::uint8_t> save_state() const {
        state::Writer out;out(std::uint32_t{0x31425453},ownership_.save_state(),transfers_.save_state());return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>20000)throw std::invalid_argument("oversized submarine transfer state");
        state::Reader in{bytes};std::uint32_t version{};std::vector<std::uint8_t> ownership,transfers;
        in(version,ownership,transfers);in.finish();
        if(version!=0x31425453)throw std::invalid_argument("unsupported submarine transfer state");
        auto next=*this;next.ownership_.load_state(ownership);next.transfers_.load_state(transfers);
        for(unsigned p=0;p<2;++p) {
            const auto& core=next.ownership_.state().cores[p];const auto& pending=next.transfers_.state()[p];
            if(pending.lane && (!core.enabled || !core.health || core.body!=next.transfers_.lane(pending.lane).body
                || (pending.descending && !next.body_health(core.body))))
                throw std::invalid_argument("submarine ownership and transfer disagree");
        }
        *this=std::move(next);
    }
private:
    DockableVehicles ownership_;SealedCoreTransfers transfers_;
    unsigned body_health(std::uint32_t id) const {
        for(const auto& body:ownership_.state().bodies)if(body.id==id)return body.health;
        throw std::invalid_argument("unknown submarine body");
    }
    std::array<SubmarineTransferResult,2> advance(const std::array<SubmarineTransferRequest,2>& requests) {
        std::array<SubmarineTransferResult,2> result{};
        std::array<DockingRequest,2> docking{};
        std::array<WaterTransferRequest,2> paths{};
        std::array<bool,2> completed{};
        transfers_.tick();
        for(unsigned p=0;p<2;++p)if(transfers_.arrived(p)) {
            result[p].arrival=transfers_.position(p);completed[p]=true;
            docking[p].eject=!transfers_.state()[p].descending;
            transfers_.release(p);
        }
        for(unsigned p=0;p<2;++p) {
            const auto& core=ownership_.state().cores[p];const auto& request=requests[p];
            if(completed[p] || !core.enabled || !core.health)continue;
            const bool wreck=core.body && !body_health(core.body);
            if(transfers_.state()[p].lane)continue; // Sealed transfers continue through disconnects.
            if(!request.connected && !wreck){result[p].ownership=DockingResult::disconnected;continue;}
            if(!request.activate && !wreck)continue;
            auto path=request.path;
            if(wreck){path.descending=false;result[p].recovery_required=true;}
            if(!path.lane){result[p].ownership=DockingResult::unavailable;continue;}
            const auto& lane=transfers_.lane(path.lane);
            if(path.descending) {
                if(core.body){result[p].ownership=DockingResult::already_docked;continue;}
                if(!body_health(lane.body)){result[p].ownership=DockingResult::unavailable;continue;}
                if(ownership_.occupant(lane.body)){result[p].ownership=DockingResult::occupied;continue;}
            } else if(core.body!=lane.body){result[p].ownership=DockingResult::unavailable;continue;}
            paths[p]=path;
        }
        const auto started=transfers_.begin(paths);
        for(unsigned p=0;p<2;++p) {
            result[p].transfer=started[p];
            if(started[p]==WaterTransferResult::started) {
                result[p].recovery_required=false;
                if(paths[p].descending)docking[p].body=transfers_.lane(paths[p].lane).body;
            }
        }
        const auto changed=ownership_.tick(docking);
        for(unsigned p=0;p<2;++p) {
            if(changed[p]!=DockingResult::none)result[p].ownership=changed[p];
            if(docking[p].body && changed[p]!=DockingResult::docked)throw std::logic_error("submarine reservation failed");
        }
        return result;
    }
};
}
