#pragma once
#include "starfox/simulation/dockable_mech.hpp"
#include "starfox/simulation/dockable_ground.hpp"
#include <variant>
#include <type_traits>
namespace starfox::simulation {
struct ArenaTurretControls {std::int8_t yaw{},elevation{};};
struct ArenaGroundDrive {
    std::uint16_t hull_yaw{},aim_yaw{};
    std::int16_t pitch{};
    std::int32_t speed{};
    std::uint8_t boost_energy{};
};
// Preserve the exact legacy mech controller/save path until a tank is present.
// Mixed layouts always resolve through one shared ground world.
class ArenaGroundController {
    using Controller=std::variant<DockableMechs,DockableGroundVehicles>;
    Controller controller_;
    static Controller make(DockableWorld world,ArenaTerrain terrain) {
        if(std::any_of(world.sites().begin(),world.sites().end(),[](const auto& s){return s.body.kind==DockBodyKind::tank;}))
            return DockableGroundVehicles{std::move(world),terrain};
        return DockableMechs{std::move(world),terrain};
    }
public:
    ArenaGroundController(DockableWorld world,ArenaTerrain terrain={}):controller_(make(std::move(world),terrain)){}
    bool has_tanks() const noexcept {return controller_.index()==1;}
    const DockableWorld& world() const {return std::visit([](const auto& c)->const DockableWorld&{return c.world();},controller_);}
    ArenaGroundDrive drive(unsigned i) const {
        return std::visit([&](const auto& c)->ArenaGroundDrive {
            const auto& d=c.drives().at(i);
            if constexpr(std::is_same_v<std::decay_t<decltype(c)>,DockableMechs>)return {d.yaw,d.yaw,d.pitch,d.speed,d.boost_energy};
            else return {d.hull_yaw,d.turret_yaw,d.gun_pitch,d.speed,d.boost_energy};
        },controller_);
    }
    std::vector<std::uint8_t> save_state() const {return std::visit([](const auto& c){return c.save_state();},controller_);}
    void load_state(std::span<const std::uint8_t> bytes){std::visit([&](auto& c){c.load_state(bytes);},controller_);}
    void damage_core(unsigned p,unsigned damage){std::visit([&](auto& c){c.damage_core(p,damage);},controller_);}
    void damage_body(std::uint32_t id,unsigned damage){std::visit([&](auto& c){c.damage_body(id,damage);},controller_);}
    bool revive_core(unsigned p,DockPoint at){return std::visit([&](auto& c){return c.revive_core(p,at);},controller_);}
    std::array<DockWorldResult,2> tick(const std::array<AllRangeControls,2>& controls,
        const std::array<DockPoint,2>& endpoints,const std::array<std::uint32_t,2>& targets,const TrigTables& trig,
        const std::array<ArenaTurretControls,2>& aim={}) {
        return std::visit([&](auto& c) {
            if constexpr(std::is_same_v<std::decay_t<decltype(c)>,DockableMechs>)return c.tick(controls,endpoints,targets,trig);
            else {
                std::array<GroundControls,2> input{};
                for(unsigned p=0;p<2;++p){input[p].movement=controls[p];input[p].turret=aim[p].yaw;input[p].elevation=aim[p].elevation;}
                return c.tick(input,endpoints,targets,trig);
            }
        },controller_);
    }
};
} // namespace starfox::simulation
