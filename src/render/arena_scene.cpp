#include "starfox/render/arena_scene.hpp"
#include "starfox/assets/shape_decoder.hpp"
#include <stdexcept>
namespace starfox::render {
namespace {
assets::Shape arena_grid() {
    assets::Shape grid;
    grid.colour_words={0xc003};
    for(int line=-8;line<=8;++line) {
        const auto first=static_cast<std::uint8_t>(grid.vertices.size());
        const int offset=line*512;
        grid.vertices.insert(grid.vertices.end(),{{-4096,0,offset},{4096,0,offset},{offset,0,-4096},{offset,0,4096}});
        grid.faces.push_back({-1,0,{0,127,0},{first,static_cast<std::uint8_t>(first+1)}});
        grid.faces.push_back({-1,0,{0,127,0},{static_cast<std::uint8_t>(first+2),static_cast<std::uint8_t>(first+3)}});
    }
    grid.word_coordinates.resize(grid.vertices.size(),true);
    return grid;
}
assets::Shape arena_crystal(int radius,std::uint8_t colour) {
    assets::Shape shape;
    shape.vertices={{radius,0,0},{-radius,0,0},{0,radius,0},{0,-radius,0},{0,0,radius},{0,0,-radius}};
    shape.word_coordinates.resize(6,true);
    shape.colour_words={static_cast<std::uint16_t>(0xc000|colour)};
    for(auto triangle:std::array<std::array<std::uint8_t,3>,8>{{{0,2,4},{2,1,4},{1,3,4},{3,0,4},
        {2,0,5},{1,2,5},{3,1,5},{0,3,5}}})
        shape.faces.push_back({-1,0,{0,0,127},{triangle[0],triangle[1],triangle[2]}});
    return shape;
}
assets::Shape arena_walker() {
    assets::Shape shape;shape.colour_words={0xc00e,0xc009};
    const auto box=[&](int x,int y,int z,int w,int h,int d,unsigned colour) {
        const auto first=static_cast<std::uint8_t>(shape.vertices.size());
        shape.vertices.insert(shape.vertices.end(),{{x-w,y-h,z-d},{x+w,y-h,z-d},{x+w,y+h,z-d},{x-w,y+h,z-d},
            {x-w,y-h,z+d},{x+w,y-h,z+d},{x+w,y+h,z+d},{x-w,y+h,z+d}});
        for(auto face:std::array<std::array<std::uint8_t,4>,6>{{{0,3,2,1},{4,5,6,7},{0,4,7,3},{1,2,6,5},{0,1,5,4},{3,7,6,2}}}) {
            for(auto& vertex:face) vertex+=first;
            shape.faces.push_back({-1,static_cast<std::uint8_t>(colour),{0,0,127},{face[0],face[1],face[2],face[3]}});
        }
    };
    box(0,-8,0,20,12,24,0);box(-14,12,0,6,12,12,1);box(14,12,0,6,12,12,1);
    box(0,-10,32,5,5,16,1);shape.word_coordinates.resize(shape.vertices.size(),true);return shape;
}
}
ArenaScene::ArenaScene(const assets::RomImage& rom,const assets::SymbolMap& symbols)
 :ship_(assets::ShapeDecoder{rom,symbols}.decode_by_name(symbols,"P1SHPARWING")),walker_(arena_walker()),grid_(arena_grid()),
  sentry_(arena_crystal(120,8)),laser_(arena_crystal(8,14)),enemy_shot_(arena_crystal(10,9)),text_(rom,symbols) {}
void ArenaScene::draw(const simulation::AllRangeState& flight,const simulation::ArenaCombatState* combat,
 const simulation::TrigTables& trig,Framebuffer& split,bool paused,std::string_view outcome_hint,const DrawView& draw_view) const {
 if(split.width()!=448 || split.height()!=192 || split.draw_scale()!=1 || split.command_buffer())
  throw std::invalid_argument("arena scene needs a 448x192 raster target");
        std::vector<render::AllRangeInstance> actors{{&grid_,3,{0,0,0}}};
        for(unsigned p=0;p<2;++p) if(flight.pilots[p].active) {
            auto pose=flight.pilots[p];const bool airborne=pose.vehicle==simulation::ArenaVehicle::flight;
            if(!airborne) pose.pitch=0; // Aiming must not lift the walker's feet off the floor.
            actors.push_back(render::all_range_pilot_instance(airborne?ship_:walker_,p+1,pose));
        }
        if(combat) {
            if((*combat).boss_health) actors.push_back({&sentry_,4,simulation::ArenaCombat::boss_position});
            unsigned id=10;
            for(const auto& shot:(*combat).shots) {
                if(shot.life) actors.push_back({shot.owner==2?&enemy_shot_:&laser_,id,shot.position});
                ++id;
            }
        }
        for(unsigned p=0;p<2;++p) {
            render::Framebuffer view(224,192);
            const auto prepared=render::prepare_all_range_view(flight.pilots[p],actors,trig);
            if(draw_view) draw_view(prepared,view,p);else draw_all_range_view(prepared,view);
            const auto mode=flight.pilots[p].vehicle;
            const char* label=mode==simulation::ArenaVehicle::flight?"ALL-RANGE":mode==simulation::ArenaVehicle::walker?"WALKER":
                mode==simulation::ArenaVehicle::landing?"LANDING":"TAKEOFF";
            text_.draw_ascii("P"+std::to_string(p+1)+"  "+label,4,4,view,14,0);
            text_.draw_ascii("BOOST "+std::to_string(flight.pilots[p].boost_energy),4,17,view,14,0);
            if(combat) {
                text_.draw_ascii("HP "+std::to_string((*combat).health[p])+"  LIVES "+std::to_string((*combat).reserves[p]),4,30,view,14,0);
                text_.draw_ascii("SENTRY "+std::to_string((*combat).boss_health),4,43,view,14,0);
                if((*combat).clear_tick) text_.draw_ascii("ARENA CLEAR",64,80,view,14,0);
                else if((*combat).lost) text_.draw_ascii("TEAM DOWN",64,80,view,14,0);
                else if((*combat).respawn[p]) text_.draw_ascii("RESPAWNING",64,80,view,14,0);
                if(!outcome_hint.empty() && ((*combat).clear_tick || (*combat).lost))
                    text_.draw_ascii(std::string(outcome_hint),40,94,view,14,0);
            }
            if(paused) text_.draw_ascii("PAUSED",80,80,view,14,0);
            for(unsigned row=0;row<192;++row) std::copy_n(view.pixels().begin()+row*224,224,
                split.pixels().begin()+row*448+p*224);
        }
}
} // namespace starfox::render
