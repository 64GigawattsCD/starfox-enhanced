#pragma once
#include "starfox/render/all_range_view.hpp"
#include "starfox/render/arena_presentation.hpp"
#include "starfox/render/scaled_text_renderer.hpp"
#include "starfox/simulation/arena_combat.hpp"
#include <functional>

namespace starfox::render {
// Shared desktop/campaign presentation. Asset owners must outlive this scene.
class ArenaScene {
public:
    ArenaScene(const assets::RomImage&,const assets::SymbolMap&);
    using DrawView=std::function<void(const AllRangeView&,Framebuffer&,unsigned)>;
    void draw(const simulation::AllRangeState&,const simulation::ArenaCombatState*,
        const simulation::TrigTables&,Framebuffer& split,bool paused,
        std::string_view outcome_hint={},const DrawView& draw_view={},const ArenaVisualState* visual=nullptr,
        std::string_view lock_hint={},std::array<std::string_view,2> pilot_names={}) const;
private:
    assets::Shape ship_,grid_,sentry_,laser_,enemy_shot_;
    ScaledTextRenderer text_;
};
} // namespace starfox::render
