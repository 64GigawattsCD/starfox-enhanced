#pragma once
#include "starfox/simulation/dockable_ground.hpp"
namespace starfox::simulation {
struct TankControls {
    std::int8_t throttle{},steering{},turret{},elevation{};
    bool boost{},brake{},transform{},connected{true};
};
using DockTankDrive=DockGroundDrive;
// Compatibility facade: existing tank-only callers and version-1 saves retain
// their controls and bytes, while both body types share one world implementation.
class DockableTanks : public DockableGroundVehicles {
public:
    DockableTanks(DockableWorld world,ArenaTerrain terrain={},AllRangeBounds bounds={})
        :DockableGroundVehicles(std::move(world),terrain,bounds) {
        for(const auto& site:this->world().sites())if(site.body.kind!=DockBodyKind::tank)
            throw std::invalid_argument("tank-only controller received another body kind");
    }
    std::array<DockWorldResult,2> tick(const std::array<TankControls,2>& input,
        const std::array<DockPoint,2>& endpoints,const std::array<std::uint32_t,2>& targets,
        const TrigTables& trig,bool paused=false) {
        std::array<GroundControls,2> controls{};
        for(unsigned p=0;p<2;++p) {
            controls[p].movement.yaw=input[p].steering;
            controls[p].movement.pitch=static_cast<std::int8_t>(-std::clamp<int>(input[p].throttle,-1,1));
            controls[p].movement.boost=input[p].boost;controls[p].movement.brake=input[p].brake;
            controls[p].movement.connected=input[p].connected;controls[p].movement.transform=input[p].transform;
            controls[p].turret=input[p].turret;controls[p].elevation=input[p].elevation;
        }
        return DockableGroundVehicles::tick(controls,endpoints,targets,trig,paused);
    }
};
} // namespace starfox::simulation
