#include "starfox/render/arena_scene.hpp"
#include "starfox/assets/shape_decoder.hpp"
#include "starfox/render/walker_model.hpp"
#include "starfox/render/dockable_mech_model.hpp"
#include "starfox/render/dockable_tank_model.hpp"
#include "starfox/render/arena_terrain.hpp"
#include "starfox/render/arena_interior.hpp"
#include <stdexcept>
#include <algorithm>
#include <cmath>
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

}
ArenaScene::ArenaScene(const assets::RomImage& rom,const assets::SymbolMap& symbols)
 :ship_(assets::ShapeDecoder{rom,symbols}.decode_by_name(symbols,"P1SHPARWING")),grid_(arena_grid()),
  sentry_(arena_crystal(120,8)),laser_(arena_crystal(8,14)),enemy_shot_(arena_crystal(10,9)),text_(rom,symbols) {}
void ArenaScene::draw(const simulation::AllRangeState& flight,const simulation::ArenaCombatState* combat,
 const simulation::TrigTables& trig,Framebuffer& split,bool paused,std::string_view outcome_hint,const DrawView& draw_view,const ArenaVisualState* visual,std::string_view lock_hint,std::array<std::string_view,2> pilot_names) const {
 if(split.width()!=448 || split.height()!=192 || split.draw_scale()!=1 || split.command_buffer())
  throw std::invalid_argument("arena scene needs a 448x192 raster target");
        std::optional<simulation::ArenaGroundController> mechs;
        if(combat && combat->mechs) {
            const auto& saved=*combat->mechs;
            mechs.emplace(simulation::DockableWorld(saved.sites,flight.interior,saved.spawn),flight.terrain);mechs->load_state(saved.controller);
        }
        // Presentation samples keep attached cores and chassis in the same pose.
        const auto& poses=visual?visual->flight:flight;
        std::vector<assets::Shape> chassis;
        if(mechs)chassis.reserve(mechs->world().sites().size());
        const auto* render_combat=visual && visual->combat?&*visual->combat:combat;
        std::array<assets::Shape,2> walkers,folding_ships;
        std::array<assets::Shape,4> weak_points;
        auto authored_sentry=sentry_;auto aim_marker=arena_crystal(40,6);
        aim_marker.faces.clear();
        for(const auto edge:std::array<std::array<std::uint8_t,2>,12>{{{0,2},{2,1},{1,3},{3,0},{0,4},{1,4},{2,4},{3,4},{0,5},{1,5},{2,5},{3,5}}})
            aim_marker.faces.push_back({-1,0,{0,0,127},{edge[0],edge[1]}});
        std::vector<ArenaTerrainPatch> ground;
        auto surfaces=arena_interior_surfaces(flight.interior);
        std::vector<render::AllRangeInstance> actors;
        for(const auto& surface:surfaces)actors.push_back({&surface.shape,surface.id,surface.position});
        if(flight.terrain.flat()) actors.push_back({&grid_,3,{0,0,0}});
        else {
            ground=arena_terrain_patches(flight.terrain);
            for(unsigned i=0;i<ground.size();++i) actors.push_back({&ground[i].shape,200+i,ground[i].position});
        }
        for(unsigned p=0;p<2;++p) if(flight.pilots[p].active) {
            auto pose=poses.pilots[p];
            const auto* previous=visual && visual->previous && visual->blend_pilot[p]?&visual->previous->pilots[p]:nullptr;
            const bool boundary=previous && previous->vehicle!=flight.pilots[p].vehicle;
            auto deployment=walker_deployment(pose,flight.terrain);
            if(boundary) {
                const auto from=walker_deployment(*previous,flight.terrain);
                const auto to=walker_deployment(flight.pilots[p],flight.terrain);
                deployment=from+(to-from)*visual->alpha;
                const int old_pitch=previous->vehicle==simulation::ArenaVehicle::flight?previous->pitch:0;
                const int new_pitch=flight.pilots[p].vehicle==simulation::ArenaVehicle::flight?flight.pilots[p].pitch:0;
                pose.pitch=static_cast<std::int16_t>(std::lround(old_pitch+(new_pitch-old_pitch)*visual->alpha));
            } else if(pose.vehicle!=simulation::ArenaVehicle::flight)pose.pitch=0;
            if(deployment>0) {
                walkers[p]=walker_model(flight.pilots[p],flight.ticks,trig,p,visual?visual->walker_turn[p]:0);
                if(visual && visual->previous && visual->blend_pilot[p]) {
                    const auto old=walker_model(visual->previous->pilots[p],visual->previous->ticks,trig,p,visual->previous_walker_turn[p]);
                    for(unsigned i=0;i<walkers[p].vertices.size();++i) {
                        auto& v=walkers[p].vertices[i];const auto& a=old.vertices[i];
                        v.x=static_cast<int>(std::lround(a.x+(v.x-a.x)*visual->alpha));
                        v.y=static_cast<int>(std::lround(a.y+(v.y-a.y)*visual->alpha));
                        v.z=static_cast<int>(std::lround(a.z+(v.z-a.z)*visual->alpha));
                    }
                }
            }
            if(deployment==0) actors.push_back(render::all_range_pilot_instance(ship_,p+1,pose));
            else {
                if(deployment<1) {
                    folding_ships[p]=folding_ship_model(ship_,deployment);
                    actors.push_back(render::all_range_pilot_instance(folding_ships[p],p+1,pose));
                    walkers[p]=deploying_walker_model(walkers[p],deployment);
                }
                // Separate IDs keep both shapes valid without merging native
                // face indices, and draw the deployed chassis over its shell.
                actors.push_back(render::all_range_pilot_instance(walkers[p],deployment==1?p+1:1000+p,pose));
            }
        }
        if(mechs) {
            const auto& world=mechs->world();
            for(unsigned i=0;i<world.sites().size();++i) {
                unsigned occupant=0;for(unsigned p=0;p<2;++p)if(world.ownership().cores[p].body==world.sites()[i].body.id)occupant=p+1;
                simulation::AllRangePilot pose;pose.position=world.body_positions()[i];pose.yaw=mechs->drive(i).hull_yaw;
                if(visual)for(const auto& body:visual->mechs)if(body.id==world.sites()[i].body.id){pose.position=body.position;pose.yaw=body.yaw;}
                auto aim=mechs->drive(i).aim_yaw;auto pitch=mechs->drive(i).pitch;
                if(visual)for(const auto& body:visual->mechs)if(body.id==world.sites()[i].body.id){aim=body.aim_yaw;pitch=body.gun_pitch;}
                const auto& site=world.sites()[i];const bool wreck=!world.ownership().bodies[i].health;
                chassis.push_back(site.body.kind==simulation::DockBodyKind::tank
                    ?dockable_tank_model(site,occupant,wreck,static_cast<std::uint16_t>(aim-pose.yaw),pitch)
                    :dockable_mech_model(site,occupant,wreck));
                actors.push_back(all_range_pilot_instance(chassis.back(),2000+i,pose));
            }
        }
        if(combat) {
            if((*combat).boss_health) {
                if(combat->boss_program) {
                    const auto stage=combat->boss_runtime.stage;
                    authored_sentry.colour_words[0]=stage==simulation::ArenaBossStage::windup?0xc006:
                        stage==simulation::ArenaBossStage::recovery?0xc00e:0xc008;
                    if(stage==simulation::ArenaBossStage::windup)
                        actors.push_back({&aim_marker,5,combat->boss_runtime.aim});
                }
                const auto core=visual && visual->boss_position?*visual->boss_position:simulation::arena_boss_position(flight.terrain,combat->boss_program,flight.ticks);
                if(combat->boss_program)for(unsigned i=0;i<combat->boss_program->weak_points.size();++i)if(combat->weak_point_health[i]) {
                    const auto& part=combat->boss_program->weak_points[i];
                    weak_points[i]=arena_crystal(part.radius,i%2?14:10);
                    actors.push_back({&weak_points[i],500+i,simulation::arena_weak_point_position(core,part)});
                    authored_sentry.colour_words[0]=0xc007;
                }
                actors.push_back({combat->boss_program?&authored_sentry:&sentry_,4,core});
            }
            unsigned id=10;
            for(const auto& shot:render_combat->shots) {
                if(shot.life) actors.push_back({shot.owner==2?&enemy_shot_:&laser_,id,shot.position});
                ++id;
            }
        }
        for(unsigned p=0;p<2;++p) {
            render::Framebuffer view(224,192);
            auto camera=poses.pilots[p];
            if(visual && visual->previous && visual->blend_pilot[p]
                && visual->previous->pilots[p].vehicle!=flight.pilots[p].vehicle) {
                const auto& before=visual->previous->pilots[p];const auto& now=flight.pilots[p];
                const int from=before.vehicle==simulation::ArenaVehicle::flight?before.pitch:0;
                const int to=now.vehicle==simulation::ArenaVehicle::flight?now.pitch:0;
                camera.vehicle=simulation::ArenaVehicle::flight;
                camera.pitch=static_cast<std::int16_t>(std::lround(from+(to-from)*visual->alpha));
            }
            if(mechs) {
                const auto body=mechs->world().ownership().cores[p].body;
                for(unsigned i=0;i<mechs->world().sites().size();++i)if(mechs->world().sites()[i].body.id==body) {
                    // Frame the tall chassis as well as its attached core;
                    // weapon elevation must not pitch a ground camera into soil.
                    camera.position=mechs->world().body_positions()[i];camera.pitch=0;
                    if(visual)for(const auto& pose:visual->mechs)if(pose.id==body)camera.position=pose.position;
                    auto shoulder=camera.position;const int side=p?90:-90;
                    shoulder[0]+=static_cast<int>((std::int64_t{side*256}*trig.cos_q15(camera.yaw)-std::int64_t{200*256}*trig.sin_q15(camera.yaw))/32768);
                    shoulder[2]-=static_cast<int>((std::int64_t{side*256}*trig.sin_q15(camera.yaw)+std::int64_t{200*256}*trig.cos_q15(camera.yaw))/32768);
                    if(shoulder[1]<=flight.terrain.highest_surface({camera.position[0],camera.position[2]},{shoulder[0],shoulder[2]})-8*256
                        && !flight.interior.sweep(camera.position,shoulder,{8*256,8*256,8*256},simulation::ArenaContactMode::enter))camera.position=shoulder;
                }
            }
            const auto prepared=render::prepare_all_range_view(camera,actors,trig,&flight.terrain,&flight.interior,p+1);
            // The chassis is a multipart model. Sort its own triangles for
            // this camera before either renderer consumes the shared mesh.
            for(const auto& draw:prepared.draws)if(draw.id>=2000 && draw.id<2000+chassis.size()) {
                auto& mesh=chassis[draw.id-2000];
                const auto depth=[&](const assets::Face& face) {
                    std::int64_t sum{};for(const auto index:face.vertex_indices) {
                        const auto& v=mesh.vertices[index];const auto& m=draw.pose.rotation_matrix;
                        sum+=std::int64_t{v.x}*m[2]+std::int64_t{v.y}*m[5]+std::int64_t{v.z}*m[8];
                    }return sum;
                };
                std::sort(mesh.faces.begin(),mesh.faces.end(),[&](const auto& a,const auto& b) {
                    const auto da=depth(a),db=depth(b);return da!=db?da>db:a.visibility_index<b.visibility_index;
                });
            }
            if(draw_view) draw_view(prepared,view,p);else draw_all_range_view(prepared,view);
            const auto mode=flight.pilots[p].vehicle;
            const auto body=mechs?mechs->world().ownership().cores[p].body:0;
            const char* label=body?"MECH":mode==simulation::ArenaVehicle::flight?"ALL-RANGE":mode==simulation::ArenaVehicle::walker?"WALKER":
                mode==simulation::ArenaVehicle::landing?"LANDING":"TAKEOFF";
            if(body)for(const auto& site:mechs->world().sites())if(site.body.id==body && site.body.kind==simulation::DockBodyKind::tank)label="TANK";
            text_.draw_ascii("P"+std::to_string(p+1)+(pilot_names[p].empty()?std::string{"  "}:" "+std::string(pilot_names[p])+" ")+label,4,4,view,14,0);
            unsigned boost=flight.pilots[p].boost_energy;
            if(body)for(unsigned i=0;i<mechs->world().sites().size();++i)if(mechs->world().sites()[i].body.id==body)boost=mechs->drive(i).boost_energy;
            text_.draw_ascii("BOOST "+std::to_string(boost)+(flight.pilots[p].ship==simulation::ArenaShip::balanced?std::string{}:" "+std::string(simulation::handling(flight.pilots[p].ship).name)),4,17,view,14,0);
            if(mechs) {
                std::string status="ARWING CORE";
                if(body)for(const auto& hull:mechs->world().ownership().bodies)if(hull.id==body)status="CHASSIS "+std::to_string(hull.health);
                text_.draw_ascii(status,4,108,view,14,0);
                text_.draw_ascii(body?"TRANSFORM: EJECT":"TRANSFORM: DOCK NEAR BAY",4,121,view,14,0);
                if(std::string_view(label)=="TANK")text_.draw_ascii(p?"AIM: NUMPAD / RIGHT STICK":"AIM: IJKL / RIGHT STICK",4,134,view,14,0);
            }
            if(combat) {
                if(combat->lock_on) {
                    const auto& lock=combat->locks[p];
                    const auto target=lock.target==1?std::string("CORE"):"PART "+std::to_string(lock.target-1);
                    text_.draw_ascii(lock.target?"LOCK "+target+" "+(lock.charge==simulation::arena_lock_ticks?std::string("READY"):std::to_string(lock.charge)+"/10"):"LOCK NONE",4,160,view,14,0);
                    text_.draw_ascii(lock_hint.empty()?std::string_view{p?"G:LOCK SPACE:FIRE":"B:LOCK C:FIRE"}:lock_hint,4,177,view,14,0);
                }
                text_.draw_ascii("HP "+std::to_string((*combat).health[p])+"  LIVES "+std::to_string((*combat).reserves[p]),4,30,view,14,0);
                text_.draw_ascii("SENTRY "+std::to_string((*combat).boss_health),4,43,view,14,0);
                if(combat->boss_program && !combat->clear_tick && !combat->lost) {
                    const auto& runtime=combat->boss_runtime;
                    text_.draw_ascii("PHASE "+std::to_string(runtime.phase+1)+"/"+std::to_string(combat->boss_program->phases.size()),4,56,view,14,0);
                    const bool guarded=std::any_of(combat->weak_point_health.begin(),combat->weak_point_health.end(),[](auto hp){return hp!=0;});
                    const auto label=guarded?std::string{"BREAK SHIELDS"}:runtime.stage==simulation::ArenaBossStage::windup
                        ?"LOCK P"+std::to_string(runtime.locked_player+1)+" "+std::to_string(combat->boss_delay)
                        :runtime.stage==simulation::ArenaBossStage::recovery || !combat->boss_program->phases[runtime.phase].recovery_only?"CORE OPEN":"CORE SHIELDED";
                    text_.draw_ascii(label,4,69,view,14,0);
                    if(!combat->boss_program->weak_points.empty()) {
                        std::string parts="PARTS";
                        for(unsigned i=0;i<combat->boss_program->weak_points.size();++i)parts+=" "+std::to_string(combat->weak_point_health[i]);
                        text_.draw_ascii(parts,4,82,view,14,0);
                    }
                }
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
