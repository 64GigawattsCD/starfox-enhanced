#include "starfox/render/all_range_view.hpp"

#include <cmath>
#include <stdexcept>
#include <unordered_set>

namespace starfox::render {
namespace {
using Vector = std::array<double, 3>;
using Basis = std::array<Vector, 3>;
double dot(const Vector& a, const Vector& b) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}
Vector normalized(Vector a) {
    const auto length = std::sqrt(dot(a, a));
    if (!std::isfinite(length) || length < 0.5)
        throw std::invalid_argument("all-range view needs valid trigonometry");
    for (auto& value : a) value /= length;
    return a;
}
Basis basis(std::uint16_t yaw, std::int16_t pitch, std::int16_t bank,
            const simulation::TrigTables& trig) {
    const auto sy = trig.sin_q15(yaw) / 32768.0;
    const auto cy = trig.cos_q15(yaw) / 32768.0;
    const auto sp = trig.sin_q15(static_cast<std::uint16_t>(pitch)) / 32768.0;
    const auto cp = trig.cos_q15(static_cast<std::uint16_t>(pitch)) / 32768.0;
    const auto right = normalized({cy, 0, -sy});
    const auto forward = normalized({sy*cp, sp, cy*cp});
    const auto down = normalized({-sy*sp, cp*(sy*sy+cy*cy), -cy*sp});
    // The cross-product construction above preserves orthogonality even when
    // interpolated cartridge sine/cosine values have a non-unit magnitude.
    const auto sb = trig.sin_q15(static_cast<std::uint16_t>(bank)) / 32768.0;
    const auto cb = trig.cos_q15(static_cast<std::uint16_t>(bank)) / 32768.0;
    Vector banked_right{}, banked_down{};
    for (unsigned axis=0; axis<3; ++axis) {
        banked_right[axis] = right[axis]*cb + down[axis]*sb;
        banked_down[axis] = down[axis]*cb - right[axis]*sb;
    }
    return {normalized(banked_right), normalized(banked_down), forward};
}
}

AllRangeInstance all_range_pilot_instance(const assets::Shape& shape,
    std::uint32_t id, const simulation::AllRangePilot& pilot) {
    return {&shape, id, pilot.position, pilot.yaw, pilot.pitch, pilot.bank, 1};
}

AllRangeView prepare_all_range_view(const simulation::AllRangePilot& pilot,
    std::span<const AllRangeInstance> actors, const simulation::TrigTables& trig,
    const simulation::ArenaTerrain* terrain,const simulation::ArenaInterior* interior,std::uint32_t camera_pilot_id) {
    if(camera_pilot_id>2)throw std::invalid_argument("invalid chase camera pilot ID");
    if (actors.size() > 1024)
        throw std::invalid_argument("all-range view actor limit exceeded");
    AllRangeView view;
    // Ground weapon elevation must not swing the chase camera below the floor.
    view.axes = basis(pilot.yaw,pilot.vehicle==simulation::ArenaVehicle::flight?pilot.pitch:0,0,trig);
    for (unsigned axis=0; axis<3; ++axis)
        view.camera[axis] = pilot.position[axis]/256.0
            - view.axes[2][axis]*420 - view.axes[1][axis]*48;
    if(terrain && !terrain->flat()) {
        const auto floor=terrain->highest_surface({pilot.position[0],pilot.position[2]},
            {static_cast<std::int32_t>(std::lround(view.camera[0]*256)),
             static_cast<std::int32_t>(std::lround(view.camera[2]*256))});
        view.camera[1]=std::min(view.camera[1],floor/256.0-48);
    }
    if(interior && !interior->solids.empty()) {
        using Point=std::array<std::int32_t,3>;
        constexpr Point clearance{8*256,8*256,8*256};
        const auto anchor=pilot.position;Point desired{};
        for(unsigned axis=0;axis<3;++axis)
            desired[axis]=static_cast<std::int32_t>(std::lround(view.camera[axis]*256));
        const auto clear=[&](const Point& end) {
            if(interior->sweep(anchor,end,clearance,simulation::ArenaContactMode::enter))return false;
            if(terrain) {
                // Each subsegment's highest terrain and lowest camera height
                // conservatively bound the entire arm, including narrow ridges.
                // This may retract slightly early on steep slopes; it cannot
                // leave the camera behind ground that blocks the pilot.
                auto from=anchor;
                for(unsigned step=1;step<=32;++step) {
                    Point to{};
                    for(unsigned axis=0;axis<3;++axis)
                        to[axis]=anchor[axis]+static_cast<int>(std::int64_t{end[axis]-anchor[axis]}*step/32);
                    const auto floor=terrain->highest_surface({from[0],from[2]},{to[0],to[2]});
                    if(std::max(from[1],to[1])+clearance[1]>floor)return false;
                    from=to;
                }
            }
            return true;
        };
        if(!clear(anchor))throw std::invalid_argument("interior camera anchor lacks clearance");
        auto safe=desired;
        if(!clear(desired)) {
            // Every accepted Q8 endpoint AND its whole approach is verified.
            // A rounded rational contact alone can cut a nearby solid corner.
            unsigned low=0,high=65536;safe=anchor;
            while(high-low>1) {
                const auto middle=low+(high-low)/2;Point candidate{};
                for(unsigned axis=0;axis<3;++axis)
                    candidate[axis]=anchor[axis]+static_cast<int>(std::int64_t{desired[axis]-anchor[axis]}*middle/65536);
                if(clear(candidate)) {low=middle;safe=candidate;}else high=middle;
            }
        }
        for(unsigned axis=0;axis<3;++axis)view.camera[axis]=safe[axis]/256.0;
    }
    double arm_squared{};
    for(unsigned axis=0;axis<3;++axis) {
        const auto distance=view.camera[axis]-pilot.position[axis]/256.;arm_squared+=distance*distance;
    }
    const bool hide_own=camera_pilot_id && interior && !interior->solids.empty() && arm_squared<200.*200.;
    std::unordered_set<std::uint32_t> ids;
    view.draws.reserve(actors.size());
    for (const auto& actor : actors) {
        if (!actor.shape || !ids.insert(actor.id).second || !std::isfinite(actor.scale)
            || actor.scale <= 0 || actor.scale > 16)
            throw std::invalid_argument("invalid all-range actor shape, identity or scale");
        if(hide_own && (actor.id==camera_pilot_id || actor.id==camera_pilot_id+999))continue;
        Vector relative{};
        for (unsigned axis=0; axis<3; ++axis)
            relative[axis] = actor.position[axis]/256.0 - view.camera[axis];
        AllRangeDraw draw{actor.shape, actor.id, {}};
        draw.pose.x = dot(relative, view.axes[0]);
        draw.pose.y = dot(relative, view.axes[1]);
        draw.pose.z = dot(relative, view.axes[2]);
        draw.pose.scale = actor.scale;
        draw.pose.subpixel_projection = true;
        draw.pose.continuous_geometry = true;
        draw.pose.use_rotation_matrix = true;
        const auto object = basis(actor.yaw, actor.pitch, actor.bank, trig);
        for (unsigned local=0; local<3; ++local)
            for (unsigned camera=0; camera<3; ++camera)
                draw.pose.rotation_matrix[local*3+camera] = static_cast<std::int16_t>(
                    std::clamp(std::lround(dot(object[local], view.axes[camera])*32768),
                               -32768L, 32767L));
        view.draws.push_back(draw);
    }
    std::sort(view.draws.begin(), view.draws.end(), [](const auto& a, const auto& b) {
        return a.pose.z != b.pose.z ? a.pose.z > b.pose.z : a.id < b.id;
    });
    return view;
}

void draw_all_range_view(const AllRangeView& view, Framebuffer& target) {
    if (target.width() != 224 || target.height() != 192 || target.draw_scale() != 1
        || target.command_buffer())
        throw std::invalid_argument("all-range software view needs a 224x192 raster target");
    target.clear(0);
    const SoftwareRenderer renderer;
    for (const auto& draw : view.draws) {
        if (!draw.shape) throw std::invalid_argument("missing all-range draw shape");
        renderer.draw(*draw.shape, draw.pose, target, false);
    }
}
} // namespace starfox::render
