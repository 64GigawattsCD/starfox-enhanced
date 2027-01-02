#include "starfox/render/all_range_view.hpp"
#include "starfox/render/arena_presentation.hpp"
#include "starfox/render/walker_model.hpp"
#include "starfox/render/dockable_mech_model.hpp"
#include "starfox/render/dockable_tank_model.hpp"
#include "starfox/render/arena_terrain.hpp"
#include "starfox/render/arena_interior.hpp"
#include <limits>
#include <string_view>
#include "starfox/render/palette.hpp"
#include "starfox/assets/runtime_bundle.hpp"
#include "starfox/assets/shape_decoder.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>
#include <cmath>
#include <stdexcept>

using namespace starfox;
namespace {
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
template<class Function> void rejects(Function function) {
    bool rejected = false;
    try { function(); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "invalid view request accepted");
}
simulation::TrigTables test_trig() {
    std::vector<std::uint8_t> bytes(0x8000);
    for (unsigned index=0; index<256; ++index) {
        const auto value=static_cast<std::uint16_t>(static_cast<std::int16_t>(
            std::lround(32767*std::sin(2*std::numbers::pi*index/256))));
        bytes[512+index*2]=static_cast<std::uint8_t>(value);
        bytes[513+index*2]=static_cast<std::uint8_t>(value>>8);
    }
    return simulation::TrigTables::load(assets::RomImage{std::move(bytes)},
        assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}
assets::Shape marker() {
    assets::Shape shape;
    shape.vertices={{-50,-30,0},{50,-30,0},{0,40,0}};
    shape.word_coordinates={true,true,true};
    shape.faces={{-1,0,{0,0,127},{0,1,2}}};
    shape.colour_words={0xc00e};
    return shape;
}
const render::RenderPose& pose(const render::AllRangeView& view, unsigned id) {
    for (const auto& item:view.draws) if (item.id==id) return item.pose;
    throw std::runtime_error("actor lost from view snapshot");
}
void close(double a, double b) { require(std::abs(a-b)<0.01, "camera transform mismatch"); }
void interior_camera_checks(const simulation::TrigTables& trig,const char* capture=nullptr) {
    using Point=std::array<std::int32_t,3>;
    simulation::AllRangePilot pilot;pilot.position={0,-128*256,0};
    simulation::ArenaInterior empty,wall{{{7,{-512,-512,-200},{512,0,-199}}}};
    const auto plain=render::prepare_all_range_view(pilot,{},trig);
    require(render::prepare_all_range_view(pilot,{},trig,nullptr,&empty).camera==plain.camera,
        "empty interior changed legacy camera");
    const auto blocked=render::prepare_all_range_view(pilot,{},trig,nullptr,&wall);
    require(blocked.camera[2]>=-191 && blocked.camera[2]<-190.9,"wall camera did not retract to clearance");
    auto partner=pilot;partner.yaw=32768;
    const auto other=render::prepare_all_range_view(partner,{},trig,nullptr,&wall);
    require(other.camera[2]>419,"blocked P1 camera affected P2 chase arm");
    const auto shape=marker();
    const std::array nearby{render::AllRangeInstance{&shape,1,pilot.position},
        render::AllRangeInstance{&shape,2,partner.position},render::AllRangeInstance{&shape,1000,pilot.position}};
    const auto close_view=render::prepare_all_range_view(pilot,nearby,trig,nullptr,&wall,1);
    require(close_view.draws.size()==1 && close_view.draws[0].id==2,"close camera hid partner or retained own shell/chassis");
    require(render::prepare_all_range_view(partner,nearby,trig,nullptr,&wall,2).draws.size()==3,
        "unobstructed partner camera lost actors");
    require(render::prepare_all_range_view(pilot,nearby,trig,nullptr,&empty,1).draws.size()==3,
        "empty room changed pilot visibility");
    simulation::ArenaInterior roof{{{2,{-1000,-170,-1000},{1000,-160,1000}}}};
    const auto under=render::prepare_all_range_view(pilot,{},trig,nullptr,&roof);
    require(under.camera[1]>=-152 && under.camera[1]<-151.9,"ceiling camera clearance failed");
    simulation::ArenaInterior room{{{1,{-500,-500,-300},{-60,0,-280}},
        {2,{60,-500,-300},{500,0,-280}},{3,{-60,-500,-300},{60,-70,-280}},
        {4,{300,-500,-280},{320,0,400}}}};
    const auto surfaces=render::arena_interior_surfaces(room);
    require(surfaces.size()==24,"interior surface count lost box faces");
    std::vector<render::AllRangeInstance> actors;
    for(const auto& surface:surfaces) {
        const auto solid_id=(surface.id-2048)/6,side=(surface.id-2048)%6;
        const auto& solid=*std::find_if(room.solids.begin(),room.solids.end(),[&](const auto& s){return s.id==solid_id;});
        require(surface.shape.vertices.size()==4 && surface.shape.faces.size()==1,"interior face topology changed");
        for(const auto& vertex:surface.shape.vertices) {
            const Point world{vertex.x+surface.position[0]/256,vertex.y+surface.position[1]/256,vertex.z+surface.position[2]/256};
            for(unsigned a=0;a<3;++a)require(world[a]==solid.minimum[a] || world[a]==solid.maximum[a],"render vertex differs from collision bounds");
            require(world[side/2]==(side%2?solid.maximum[side/2]:solid.minimum[side/2]),"surface ID lost face identity");
        }
        actors.push_back({&surface.shape,surface.id,surface.position});
    }
    auto reversed=room;std::reverse(reversed.solids.begin(),reversed.solids.end());
    const auto reversed_surfaces=render::arena_interior_surfaces(reversed);
    for(unsigned i=0;i<surfaces.size();++i)require(surfaces[i].id==reversed_surfaces[i].id
        && surfaces[i].position==reversed_surfaces[i].position,"surface reorder changed render identities");
    if(capture) {
        render::Framebuffer split(448,384);
        for(unsigned p=0;p<4;++p) {
            auto observer=pilot;observer.vehicle=simulation::ArenaVehicle::walker;observer.position={0,-24*256,p?-100*256:-800*256};
            observer.yaw=p?32768:0;
            if(p==2){observer.position={-200*256,-24*256,-700*256};observer.yaw=8192;}
            if(p==3){observer.position={200*256,-700*256,-500*256};observer.yaw=0;observer.pitch=8192;observer.vehicle=simulation::ArenaVehicle::flight;}
            render::Framebuffer target(224,192);
            render::draw_all_range_view(render::prepare_all_range_view(observer,actors,trig,nullptr,&room),target);
            require(std::count_if(target.pixels().begin(),target.pixels().end(),[](auto pixel){return pixel!=0;})>100,
                "interior diagnostic surface view is blank");
            for(unsigned row=0;row<192;++row)std::copy_n(target.pixels().begin()+row*224,224,split.pixels().begin()+(row+(p/2)*192)*448+(p%2)*224);
        }
        render::write_bmp(split,capture);
    }
    auto walker=pilot;walker.vehicle=simulation::ArenaVehicle::walker;walker.position[1]=-24*256;walker.speed=0;
    const auto verify=[&](const simulation::AllRangePilot& body,const simulation::ArenaInterior& solids,
        const simulation::ArenaTerrain* ground) {
        const auto before=body;const auto view=render::prepare_all_range_view(body,{},trig,ground,&solids);
        Point end{};for(unsigned a=0;a<3;++a)end[a]=static_cast<int>(std::lround(view.camera[a]*256));
        require(!solids.sweep(body.position,end,{8*256,8*256,8*256},simulation::ArenaContactMode::enter),
            "camera arm crossed expanded solid");
        for(unsigned step=0;step<=1024;++step) {
            Point point{};for(unsigned a=0;a<3;++a)
                point[a]=body.position[a]+static_cast<int>(std::int64_t{end[a]-body.position[a]}*step/1024);
            if(ground)require(point[1]+8*256<=ground->surface_y(point[0],point[2])+1,"camera arm crossed terrain");
        }
        require(body==before,"camera mutated pilot state");
        return view;
    };
    simulation::ArenaTerrain flat;
    for(unsigned yaw=0;yaw<65536;yaw+=512) {
        walker.yaw=static_cast<std::uint16_t>(yaw);
        const auto view=verify(walker,room,&flat);
        auto reordered=room;std::reverse(reordered.solids.begin(),reordered.solids.end());
        require(view.camera==verify(walker,reordered,&flat).camera,"solid reorder changed chase camera");
    }
    simulation::ArenaTerrain ridge;for(unsigned x=0;x<9;++x)ridge.elevations[4*9+x]=512;
    simulation::ArenaInterior distant{{{1,{3000,-1000,3000},{3100,0,3100}}}};
    walker.position={0,0,200*256};walker.position[1]=ridge.surface_y(0,walker.position[2])-24*256;walker.yaw=0;
    const auto ridge_view=verify(walker,distant,&ridge);
    require(ridge_view.camera[2]>-200,"camera arm did not retract at intervening ridge");
    auto embedded=pilot;embedded.position[2]=-200*256;
    rejects([&]{static_cast<void>(render::prepare_all_range_view(embedded,{},trig,nullptr,&wall));});
}

void terrain_checks(const simulation::TrigTables& trig,const char* capture=nullptr) {
    simulation::ArenaTerrain terrain;
    require(terrain.flat() && terrain.surface_y(0,0)==0,"default terrain changed flat floor");
    for(unsigned z=0;z<9;++z)for(unsigned x=0;x<9;++x)terrain.elevations[z*9+x]=static_cast<std::uint16_t>(x*16+z*8);
    terrain.validate();const auto mesh=render::arena_terrain_model(terrain);
    require(mesh.vertices.size()==81 && mesh.faces.size()==128,"terrain mesh topology changed");
    for(unsigned i=0;i<81;++i) {
        const auto& p=mesh.vertices[i];
        require(terrain.surface_y(p.x*256,p.z*256)==p.y*256,"rendered terrain vertex disagrees with collision height");
    }
    for(const auto& face:mesh.faces) {
        const auto& a=mesh.vertices[face.vertex_indices[0]];
        const auto& b=mesh.vertices[face.vertex_indices[1]];
        const auto& c=mesh.vertices[face.vertex_indices[2]];
        // Interior barycentric point uses exact Q8 coordinates, avoiding a
        // comparison that only proves grid vertices and misses the diagonal.
        const auto x=(a.x*2+b.x+c.x)*64,z=(a.z*2+b.z+c.z)*64;
        require(terrain.surface_y(x,z)==(a.y*2+b.y+c.y)*64,"triangle plane differs from sampled surface");
        require(face.normal.y<0,"terrain face normal points underground");
    }
    require(terrain.surface_y(std::numeric_limits<int>::min(),std::numeric_limits<int>::max())==-64*256,
        "terrain border clamping overflowed");
    terrain={};terrain.elevations[1]=128;terrain.elevations[9]=256;
    require(terrain.surface_y(-3584*256,-3584*256)==-192*256,"height field used a bilinear saddle instead of mesh triangles");
    terrain={};for(unsigned z=0;z<9;++z)terrain.elevations[z*9+4]=512;
    require(terrain.highest_surface({-4096*256,0},{4096*256,0})==-512*256,"segment missed a ridge between endpoints");
    for(unsigned i=0;i<81;++i)terrain.elevations[i]=static_cast<std::uint16_t>((i*137+i*i*31)%513);
    for(int test=0;test<12;++test) {
        const std::array from{(-4000+test*41)*256,(-3600+test*317)*256};
        const std::array to{(3990-test*103)*256,(3400-test*211)*256};
        const auto bound=terrain.highest_surface(from,to);
        require(bound==terrain.highest_surface(to,from),"terrain segment bound depends on direction");
        auto sampled=0;
        for(int step=0;step<=8192;++step) {
            const auto x=from[0]+static_cast<int>(std::int64_t{to[0]-from[0]}*step/8192);
            const auto z=from[1]+static_cast<int>(std::int64_t{to[1]-from[1]}*step/8192);
            sampled=std::min(sampled,terrain.surface_y(x,z));
        }
        require(bound<=sampled && sampled-bound<=256,"terrain segment bound misses ground or is excessively conservative");
    }
    auto bad=terrain;bad.elevations[40]=513;rejects([&]{bad.validate();});
    rejects([&]{static_cast<void>(render::arena_terrain_model(bad));});
    simulation::AllRangePilot pilot;pilot.position={0,-700*256,-3000*256};pilot.pitch=4096;
    const auto scene=render::arena_terrain_model(terrain);
    auto walker=pilot;walker.vehicle=simulation::ArenaVehicle::walker;
    walker.position[1]=terrain.surface_y(walker.position[0],walker.position[2])-24*256;
    const auto ground_view=render::prepare_all_range_view(walker,{},trig,&terrain);
    const auto bound=terrain.highest_surface({walker.position[0],walker.position[2]},
        {static_cast<int>(std::lround(ground_view.camera[0]*256)),static_cast<int>(std::lround(ground_view.camera[2]*256))});
    require(ground_view.camera[1]<=bound/256.0-48,"terrain chase camera went underground");
    for(const auto& face:scene.faces) {
        const auto& a=scene.vertices[face.vertex_indices[0]];
        const auto& b=scene.vertices[face.vertex_indices[1]];
        const auto& c=scene.vertices[face.vertex_indices[2]];
        const auto x=(a.x*2+b.x+c.x)*64,z=(a.z*2+b.z+c.z)*64;
        require(terrain.surface_y(x,z)==(a.y*2+b.y+c.y)*64,"noncoplanar terrain mesh disagrees with collision plane");
    }
    const std::array actors{render::AllRangeInstance{&scene,3,{0,0,0}}};
    render::Framebuffer image(224,192);
    render::draw_all_range_view(render::prepare_all_range_view(pilot,actors,trig),image);
    require(std::count_if(image.pixels().begin(),image.pixels().end(),[](auto p){return p!=0;})>1000,
        "authored terrain mesh is not visible from the arena camera");
    simulation::ArenaTerrain hills;
    for(unsigned z=0;z<9;++z)for(unsigned x=0;x<9;++x)
        hills.elevations[z*9+x]=static_cast<std::uint16_t>((4-std::abs(static_cast<int>(x)-4))*48
            +(4-std::abs(static_cast<int>(z)-4))*64);
    const auto patches=render::arena_terrain_patches(hills);
    require(patches.size()==128,"terrain patch count changed");
    for(unsigned p=0;p<2;++p) {
        simulation::AllRangePilot subject;subject.vehicle=simulation::ArenaVehicle::walker;
        subject.position={-32*256,0,(p?-1333:1333)*256};subject.yaw=p?32768:0;
        subject.position[1]=hills.surface_y(subject.position[0],subject.position[2])-24*256;
        const auto model=render::walker_model(subject,160,trig,p);
        std::vector<render::AllRangeInstance> visible;
        for(unsigned i=0;i<patches.size();++i)visible.push_back({&patches[i].shape,200+i,patches[i].position});
        visible.push_back(render::all_range_pilot_instance(model,p+1,subject));
        render::Framebuffer composed(224,192);
        render::draw_all_range_view(render::prepare_all_range_view(subject,visible,trig,&hills),composed);
        require(std::count(composed.pixels().begin(),composed.pixels().end(),14)>60,
            "terrain draw order covered the visible walker body");
    }
    if(capture) {
        require(!std::filesystem::exists(capture),"terrain capture already exists");
        render::write_bmp(image,capture);
    }
}
void interior_path_checks(const simulation::TrigTables& trig) {
    simulation::ArenaInterior corner{{{1,{300,-800,-1000},{316,0,-300}}}};
    simulation::ArenaCombat combat({},corner);auto setup=combat.state();
    setup.flight.pilots[0].position={260*256,-256*256,-700*256};
    setup.flight.pilots[0].yaw=8192;setup.flight.pilots[0].speed=40*256;combat.restore(setup);
    const auto before=combat.state();std::array<simulation::AllRangeControls,2> input{};input[0].boost=true;
    combat.tick(input,{},trig);const auto after=combat.state();const auto paths=combat.motions();
    require(paths[0].path_size>1,"combat discarded wall-slide waypoints");
    render::ArenaPresentation view;view.observe(before.flight,&before);
    view.observe(after.flight,&after,0,false,&paths);
    const auto half=view.sample(.5);
    require(half.blend_pilot[0] && half.blend_pilot[1],"interior path did not blend independently");
    require(half.flight.pilots[0].position[0]>(before.flight.pilots[0].position[0]+after.flight.pilots[0].position[0])/2+4*256,
        "interior pose used endpoint chord instead of actual wall slide");
    for(unsigned step=0;step<=100;++step) {
        const auto sample=view.sample(step/100.);
        for(unsigned p=0;p<2;++p) {
            const auto point=sample.flight.pilots[p].position;
            require(!corner.sweep(point,point,simulation::AllRangeFlight::body_half_extent,simulation::ArenaContactMode::enter),
                "interpolated body entered wall");
            static_cast<void>(render::prepare_all_range_view(sample.flight.pilots[p],{},trig,&sample.flight.terrain,&corner));
        }
        require(sample.combat->flight==sample.flight,"path interpolation lost combat visual state");
    }
    require(view.sample(0).flight.pilots[0].position==before.flight.pilots[0].position
        && view.sample(0).flight.pilots[1].position==before.flight.pilots[1].position && view.sample(1).flight==after.flight,
        "interior path lost exact endpoints");
    view.observe(after.flight,&after,0,false,&paths);
    require(view.sample(.5).flight==half.flight,"repeated presentation discarded valid path");
    for(unsigned kind=0;kind<4;++kind) {
        auto bad=paths;
        if(kind==0)bad[0].path_size=5;
        if(kind==1)bad[0].position[0]+=256;
        if(kind==2)bad[0].path[0]={310*256,-256*256,-700*256};
        if(kind==3)bad[0].path[0]={20000*256,-256*256,-700*256};
        view.observe(before.flight,&before,0,true);view.observe(after.flight,&after,0,false,&bad);
        require(!view.sample(.5).blend_pilot[0] && view.sample(.5).blend_pilot[1],
            "invalid path blended or discarded partner history");
    }
    view.observe(before.flight,&before,0,true);view.observe(after.flight,&after);
    require(view.sample(.5).flight==after.flight,"missing interior path used unsafe chord");
    const auto paused_paths=combat.motions();combat.tick(input,{},trig,true);
    require(combat.state()==after && combat.motions()==paused_paths,"paused combat changed retained paths");
    combat.restore(after);
    for(unsigned p=0;p<2;++p)require(combat.motions()[p].path_size==1
        && combat.motions()[p].path[0]==after.flight.pilots[p].position,"restore retained stale combat paths");
    simulation::AllRangeFlight transitioning(2,{}, {},corner);unsigned boundaries{};
    for(unsigned tick=0;tick<25;++tick) {
        const auto old=transitioning.state();std::array<simulation::AllRangeControls,2> controls{};
        controls[0].transform=tick==0 || tick==12;transitioning.tick(controls,trig);
        const auto& next=transitioning.state();
        view.observe(old,nullptr,0,true);view.observe(next,nullptr,0,false,&transitioning.motions());
        if(old.pilots[0].vehicle!=next.pilots[0].vehicle) {
            ++boundaries;require(view.sample(.5).blend_pilot[0],"interior transformation boundary snapped");
            require(view.sample(0).flight.pilots[0].position==old.pilots[0].position
                && view.sample(1).flight==next,"interior transformation endpoints changed");
        }
    }
    require(boundaries==4,"interior fixture missed a transformation boundary");
    simulation::ArenaTerrain hills;
    for(unsigned z=0;z<9;++z)for(unsigned x=0;x<9;++x)hills.elevations[z*9+x]=static_cast<std::uint16_t>(x*20+z*10);
    simulation::AllRangeFlight walkers(2,{},hills,corner);auto ground=walkers.state();
    ground.pilots[0].position={270*256,0,-700*256};
    ground.pilots[0].position[1]=hills.surface_y(ground.pilots[0].position[0],ground.pilots[0].position[2])-24*256;
    ground.pilots[0].vehicle=simulation::ArenaVehicle::walker;ground.pilots[0].speed=16*256;ground.pilots[0].yaw=8192;
    walkers.restore(ground);input[0].pitch=-1;
    for(unsigned tick=0;tick<40;++tick) {
        const auto old=walkers.state();walkers.tick(input,trig);
        view.observe(old,nullptr,0,true);view.observe(walkers.state(),nullptr,0,false,&walkers.motions());
        for(unsigned step=0;step<=16;++step) {
            const auto visual=view.sample(step/16.);const auto& pose=visual.flight.pilots[0];
            require(pose.position[1]==hills.surface_y(pose.position[0],pose.position[2])-24*256,
                "interpolated walker lost terrain contact");
            require(!corner.sweep(pose.position,pose.position,simulation::AllRangeFlight::body_half_extent,simulation::ArenaContactMode::enter),
                "terrain-corrected interpolation entered wall");
        }
    }
}

void mech_presentation_checks(const simulation::TrigTables& trig) {
    using namespace simulation;
    DockSite a{{10,DockBodyKind::mech,100}},b;
    a.position={-48,-104,-1400};a.half_extent={32,104,32};a.socket_offset={0,-152,0};a.egress_offset={0,-224,0};
    b=a;b.body.id=20;b.position[0]=48;
    const auto original_site=a;
    const auto empty=render::dockable_mech_model(a,0,false),occupied=render::dockable_mech_model(a,1,false),wreck=render::dockable_mech_model(a,1,true);
    require(empty.vertices.size()==224 && empty.faces.size()==368,"native chassis mesh budget changed");
    require(empty.vertices==occupied.vertices && empty.vertices==wreck.vertices,"occupancy changed physical model silhouette");
    require(empty.colour_words!=occupied.colour_words && wreck.colour_words!=occupied.colour_words,"chassis states lack distinct materials");
    for(const auto& point:empty.vertices)require(std::abs(point.x)<=32 && std::abs(point.y)<=104 && std::abs(point.z)<=32,"chassis art escapes collision envelope");
    for(const auto& face:empty.faces) {
        require(face.vertex_indices.size()==3 && face.visibility_index>=0 && unsigned(face.visibility_index)<empty.visibilities.size(),"chassis facing data missing");
        for(const auto index:face.vertex_indices)require(index<empty.vertices.size(),"native chassis vertex index overflow");
    }
    require(a==original_site,"chassis art changed authored geometry");
    ArenaCombat game{{},{},std::nullopt,{},false,{a,b}};
    render::ArenaPresentation view;view.observe(game.state().flight,&game.state());
    std::array<AllRangeControls,2> input{};input[0].transform=input[1].transform=true;
    game.tick(input,{},trig,false,{10,20});view.observe(game.state().flight,&game.state());
    auto sample=view.sample(.5);
    require(!sample.blend_pilot[0] && !sample.blend_pilot[1],"docking blended through socket hull");
    input={};input[0].yaw=1;input[0].pitch=-1;input[0].boost=true;input[1].brake=true;
    const auto before=game.state();game.tick(input,{},trig);const auto after=game.state();
    view.observe(after.flight,&after);
    sample=view.sample(.5);
    require(sample.mechs.size()==2 && sample.mechs[0].blended && sample.blend_pilot[0],"moving chassis did not interpolate");
    require(sample.flight.pilots[0].position!=after.flight.pilots[0].position
        && sample.flight.pilots[0].position!=before.flight.pilots[0].position,"chassis midpoint snapped");
    for(unsigned p=0;p<2;++p)for(unsigned axis=0;axis<3;++axis)
        require(sample.flight.pilots[p].position[axis]==sample.mechs[p].position[axis]+a.socket_offset[axis]*256,"visible core separated from chassis socket");
    require(sample.mechs[1].position==view.sample(1).mechs[1].position,"parked partner moved");
    require(sample.flight.pilots[0].yaw==sample.mechs[0].yaw,"core/chassis headings diverged");
    require(game.state()==after,"presentation mutated simulation");
    render::ArenaPresentation changed_layout;changed_layout.observe(before.flight,&before);
    auto legacy=after;legacy.mechs.reset();changed_layout.observe(legacy.flight,&legacy);
    require(changed_layout.sample(.5).flight==legacy.flight && !changed_layout.sample(.5).blend_pilot[0],"removed chassis kept stale pose history");
    view.observe(after.flight,&after);require(view.sample(.5).flight==sample.flight,"repeated frame discarded mech history");
    view.observe(after.flight,&after,0,true);require(view.sample(0).flight==after.flight,"pause blended chassis backwards");
    input={};input[0].transform=true;input[1].brake=true;
    game.tick(input,{},trig);view.observe(game.state().flight,&game.state());sample=view.sample(.5);
    require(!sample.blend_pilot[0] && sample.flight.pilots[0]==game.state().flight.pilots[0],"ejected core crossed its hull");
    require(sample.blend_pilot[1],"ejection interrupted independent partner interpolation");
    require(!sample.mechs[0].blended && sample.mechs[1].blended,"ejection snapped wrong chassis");
    input={};input[1].brake=true;game.tick(input,{},trig);view.observe(game.state().flight,&game.state());
    require(view.sample(.5).blend_pilot[0],"free Arwing did not regain interpolation after ejection");
    view.observe(game.state().flight,&game.state(),1);require(!view.sample(.5).blend_pilot[0],"scene change kept stale mech history");
    // Exercise both moving bodies and mixed flight at sub-tick fractions. A
    // presentation sample must never penetrate the independently drawn hulls.
    ArenaCombat moving{{},{},std::nullopt,{},false,{a,b}};
    render::ArenaPresentation mixed;input={};input[0].transform=input[1].transform=true;
    moving.tick(input,{},trig,false,{10,20});mixed.observe(moving.state().flight,&moving.state());
    unsigned blended{};
    for(unsigned tick=0;tick<100;++tick) {
        input={};input[0].pitch=input[1].pitch=-1;input[0].yaw=1;input[1].yaw=-1;
        if(tick==35)input[0].transform=true;
        if(tick==60)input[1].transform=true;
        moving.tick(input,{},trig);mixed.observe(moving.state().flight,&moving.state());
        const auto authoritative=moving.state();
        for(const double fraction:{0.,.125,.5,.875,1.}) {
            const auto v=mixed.sample(fraction);
            for(unsigned i=0;i<2;++i) {
                blended+=v.mechs[i].blended;
                require(v.mechs[i].position[1]==-104*256,"chassis floated off terrain");
                const ArenaInterior box{{{1,{-32,-104,-32},{32,104,32}}}};
                auto other=v.mechs[1-i].position;
                for(unsigned axis=0;axis<3;++axis)other[axis]-=v.mechs[i].position[axis];
                require(!box.sweep(other,other,{32*256,104*256,32*256},ArenaContactMode::enter),"interpolated chassis overlapped partner");
                for(unsigned pilot=0;pilot<2;++pilot)if(v.flight.pilots[pilot].active) {
                    auto core=v.flight.pilots[pilot].position;
                    for(unsigned axis=0;axis<3;++axis)core[axis]-=v.mechs[i].position[axis];
                    require(!box.sweep(core,core,{24*256,24*256,24*256},ArenaContactMode::enter),"interpolated core entered chassis hull");
                }
            }
        }
        require(moving.state()==authoritative,"sub-frame sampling changed combat");
    }
    require(blended>100,"mech presentation silently disabled smoothing");
}
void presentation_checks(const simulation::TrigTables& trig) {
    mech_presentation_checks(trig);
    {
        simulation::ArenaCombat moving({}, {},simulation::patrol_sentry_program());
        render::ArenaPresentation view;view.observe(moving.state().flight,&moving.state());
        moving.tick({}, {},trig);const auto saved=moving.state();view.observe(saved.flight,&saved);
        const auto endpoint=simulation::arena_boss_position(saved.flight.terrain,saved.boss_program,1);
        require(view.sample(0).boss_position->at(0)==0 && view.sample(1).boss_position==endpoint
            && view.sample(.5).boss_position->at(0)==std::lround(endpoint[0]*.5),"patrol interpolation wrong");
        require(moving.state()==saved,"patrol presentation mutated simulation");
        view.observe(saved.flight,&saved,0,true);
        require(view.sample(0).boss_position==endpoint,"patrol pause did not snap");
        auto changed=saved;changed.flight.ticks++;changed.boss_program->patrol->extent=48;
        view.observe(changed.flight,&changed);
        require(!view.sample(.5).previous,"changed patrol retained interpolation history");
    }

    {
        simulation::AllRangeFlight actual;auto initial=actual.state();
        for(auto& pilot:initial.pilots) {pilot.vehicle=simulation::ArenaVehicle::walker;pilot.speed=0;pilot.position[1]=-24*256;}
        initial.pilots[0].yaw=65024;initial.pilots[1].yaw=512;actual.restore(initial);
        render::ArenaPresentation turning;turning.observe(actual.state());
        std::array<simulation::AllRangeControls,2> controls{};controls[0].yaw=1;controls[1].yaw=-1;
        actual.tick(controls,trig);const auto saved=actual.state();turning.observe(saved);
        const auto first=turning.sample(.5);
        require(first.walker_turn==std::array<int,2>{1024,-1024} && first.previous_walker_turn==std::array<int,2>{},
            "independent walker turning or wraparound not detected");
        require(turning.sample(1).walker_turn==first.walker_turn,"endpoint lost turn animation");
        turning.observe(saved);require(turning.sample(.5).walker_turn==first.walker_turn,"paused observation lost turn animation");
        turning.observe(saved,nullptr,0,true);
        require(turning.sample(1).walker_turn==first.walker_turn && !turning.sample(.5).previous,
            "pause snap reset the frozen turn pose");
        controls[0].yaw=0;actual.tick(controls,trig);turning.observe(actual.state());
        const auto stopped=turning.sample(.5);
        require(stopped.walker_turn==std::array<int,2>{0,-1024} && stopped.previous_walker_turn==first.walker_turn,
            "stopping one walker discarded the partner or settling pose");
        auto reset=actual.state();reset.ticks+=2;turning.observe(reset);
        require(turning.sample(.5).walker_turn==std::array<int,2>{} && turning.sample(.5).previous_walker_turn==std::array<int,2>{},
            "missed ticks retained stale turn animation");
        turning.observe(saved,nullptr,2,true);
        require(turning.sample(.5).walker_turn==std::array<int,2>{},"checkpoint/scene reset retained turn history");
        for(unsigned kind=0;kind<5;++kind) {
            auto discontinuous=saved;++discontinuous.ticks;discontinuous.pilots[0].yaw+=1024;
            discontinuous.pilots[1].yaw-=1024;
            if(kind==0)discontinuous.pilots[0].active=false;
            if(kind==1)discontinuous.pilots[0].vehicle=simulation::ArenaVehicle::taking_off;
            if(kind==2)discontinuous.pilots[0].position[0]+=256;
            if(kind==3)discontinuous.pilots[0].speed=8*256;
            if(kind==4)discontinuous.pilots[0].yaw+=1024;
            turning.observe(saved,nullptr,0,true);turning.observe(discontinuous);
            require(turning.sample(.5).walker_turn==std::array<int,2>{0,-1024},
                "invalid/stale walker turn affected independent pilot detection");
        }
        require(saved.pilots[0].position==initial.pilots[0].position && saved.pilots[1].position==initial.pilots[1].position,
            "turn-in-place changed pilot positions");
    }
    render::ArenaPresentation view;
    auto before=simulation::AllRangeFlight{}.state();
    before.pilots[0].yaw=65500;before.pilots[1].yaw=36;
    auto after=before;++after.ticks;
    after.pilots[0].position[0]+=20*256;after.pilots[1].position[2]-=12*256;
    after.pilots[0].yaw=36;after.pilots[1].yaw=65500;
    view.observe(before);view.observe(after);
    const auto half=view.sample(.5);
    require(half.flight.pilots[0].position[0]==before.pilots[0].position[0]+10*256
        && half.flight.pilots[1].position[2]==before.pilots[1].position[2]-6*256,
        "pilot interpolation lost independent motion");
    require(half.flight.pilots[0].yaw==0 && half.flight.pilots[1].yaw==0,"yaw interpolation crossed the long arc");
    require(view.sample(1).flight==after && view.sample(2).flight==after,"current endpoint changed");
    require(view.sample(-1).flight.pilots==before.pilots,"previous endpoint changed");
    rejects([&]{static_cast<void>(view.sample(std::numeric_limits<double>::quiet_NaN()));});
    view.observe(after);require(view.sample(.5).flight==half.flight,"same-frame observation discarded history");
    auto snap_check=[&](auto changed,std::uint64_t scene=0,bool snap=false) {
        view.observe(before, nullptr,0,true);view.observe(changed,nullptr,scene,snap);
        require(view.sample(.5).flight==changed,"discontinuity interpolated stale history");
    };
    auto changed=after;changed.ticks+=2;snap_check(changed);
    changed=before;changed.pilots[0].position[0]+=256;snap_check(changed);
    changed=after;changed.terrain.elevations[0]=10;snap_check(changed);
    changed=after;changed.interior.solids={{1,{1000,-200,1000},{1100,0,1100}}};snap_check(changed);
    snap_check(after,1);snap_check(after,0,true);
    view.observe(after);require(view.sample(0).flight==after,"unpause moved back into old history");
    for(unsigned kind=0;kind<3;++kind) {
        changed=after;
        if(kind==0)changed.pilots[0].active=false;
        if(kind==1)changed.pilots[0].vehicle=simulation::ArenaVehicle::landing;
        if(kind==2)changed.pilots[0].position[0]+=200*256;
        view.observe(before,nullptr,0,true);view.observe(changed);
        const auto sample=view.sample(.5);
        require(sample.flight.pilots[0]==changed.pilots[0] && !sample.blend_pilot[0]
            && sample.blend_pilot[1],"one pilot discontinuity affected the partner");
    }
    auto dead=before;dead.pilots[0].active=false;
    view.observe(dead,nullptr,0,true);view.observe(after);
    require(!view.sample(.5).blend_pilot[0],"respawn interpolated from dead position");
    before.terrain.elevations[40]=512;
    before.pilots[0].vehicle=simulation::ArenaVehicle::walker;
    before.pilots[0].position={-32*256,before.terrain.surface_y(-32*256,0)-24*256,0};
    after=before;++after.ticks;after.pilots[0].position[0]=32*256;
    after.pilots[0].position[1]=after.terrain.surface_y(32*256,0)-24*256;
    view.observe(before,nullptr,0,true);view.observe(after);
    require(view.sample(.5).flight.pilots[0].position[1]==-536*256,"walker interpolation cut through triangle ridge");
    before.pilots[0].vehicle=after.pilots[0].vehicle=simulation::ArenaVehicle::flight;
    view.observe(before,nullptr,0,true);view.observe(after);
    require(view.sample(.5).flight.pilots[0].position[1]<=-536*256,"interpolated flight went below ground");
    simulation::ArenaCombatState old,newer;old.flight=before;newer.flight=after;
    old.shots[0]={{0,-100*256,0},{0,0,100*256},10,0};
    newer.shots[0]=old.shots[0];--newer.shots[0].life;newer.shots[0].position[2]+=100*256;
    newer.shots[1]={{1,2,3},{0,0,100*256},10,1}; // newly spawned
    old.shots[2]=old.shots[0]; // removed this tick
    old.shots[3]=old.shots[0];newer.shots[3]=newer.shots[0];newer.shots[3].owner=1;
    old.shots[4]=old.shots[0];newer.shots[4]=newer.shots[0];newer.shots[4].position[0]=100;
    const auto saved_old=old,saved_new=newer;
    view.observe(old.flight,&old,0,true);view.observe(newer.flight,&newer);
    const auto shots=view.sample(.5);
    require(shots.combat->shots[0].position[2]==50*256,"continuing shot not interpolated");
    for(unsigned i=1;i<5;++i)require(shots.combat->shots[i]==newer.shots[i],"spawned, removed or reused shot interpolated");
    require(shots.combat->flight==shots.flight,"visual combat flight disagrees with pilot view");
    require(old==saved_old && newer==saved_new,"presentation mutated simulation input");
    old.lock_on=newer.lock_on=true;old.shots[0].lock_target=newer.shots[0].lock_target=1;
    newer.shots[0].velocity[0]=8*256;newer.shots[0].position[0]=8*256;
    view.observe(old.flight,&old,0,true);view.observe(newer.flight,&newer);
    require(view.sample(.5).combat->shots[0].position[0]==4*256,"steering guided shot failed to interpolate");
    newer.lock_on=false;view.observe(newer.flight,&newer);
    require(!view.sample(.5).previous,"targeting mode change retained history");
    view.observe(after,nullptr);require(!view.sample(.5).previous,"combat-mode change retained history");
    // Drive genuine simulation transitions, including a banked/aimed entry,
    // rather than teaching the test the renderer's transition classifier.
    for(bool hills:{false,true}) {
        simulation::ArenaTerrain ground;if(hills)ground.elevations.fill(100);
        simulation::AllRangeFlight actual(2,{},ground);
        auto initial=actual.state();initial.pilots[0].pitch=4096;initial.pilots[0].bank=2048;
        actual.restore(initial);
        unsigned boundaries=0;
        for(unsigned tick=0;tick<25;++tick) {
            const auto old_state=actual.state();
            std::array<simulation::AllRangeControls,2> controls{};
            controls[0].transform=tick==0 || tick==12;
            actual.tick(controls,trig);
            const auto& next=actual.state();
            view.observe(old_state,nullptr,0,true);view.observe(next);
            if(old_state.pilots[0].vehicle!=next.pilots[0].vehicle) {
                ++boundaries;const auto visual=view.sample(.5);
                require(visual.blend_pilot[0],"valid simulation transformation snapped");
                require(visual.flight.pilots[0].position[1]==(old_state.pilots[0].position[1]+next.pilots[0].position[1])/2,
                    "transition boundary lost its intermediate altitude");
                require(view.sample(0).flight.pilots[0].position==old_state.pilots[0].position,
                    "transition's previous position is not exact");
                require(view.sample(1).flight==next,"transition changed current physics endpoint");
                require(visual.blend_pilot[1],"transform interrupted the partner's interpolation");
                auto invalid=next;invalid.pilots[0].position[0]+=256;
                view.observe(old_state,nullptr,0,true);view.observe(invalid);
                require(!view.sample(.5).blend_pilot[0],"unexpected relocation blended across vehicle modes");
            }
        }
        require(boundaries==4,"test did not exercise all four transformation boundaries");
    }
    simulation::AllRangeFlight low;
    auto near_floor=low.state();near_floor.pilots[0].position[1]=-32*256;low.restore(near_floor);
    std::array<simulation::AllRangeControls,2> landing{};landing[0].transform=true;
    low.tick(landing,trig);view.observe(near_floor,nullptr,0,true);view.observe(low.state());
    require(low.state().pilots[0].vehicle==simulation::ArenaVehicle::walker && view.sample(.5).blend_pilot[0],
        "single-tick low landing did not interpolate");

}
void checks(const simulation::TrigTables& trig,const char* terrain_capture=nullptr) {
    presentation_checks(trig);
    interior_path_checks(trig);
    terrain_checks(trig,terrain_capture);
    auto shape=marker();
    simulation::AllRangeFlight flight;
    auto walking=flight.state().pilots[0];walking.vehicle=simulation::ArenaVehicle::walker;
    walking.position={0,-24*256,0};walking.speed=8*256;
    const auto before_walking=walking;
    auto transitioning=walking;transitioning.vehicle=simulation::ArenaVehicle::landing;
    simulation::ArenaTerrain deployment_ground;
    for(unsigned n=0;n<=13;++n) {
        transitioning.position[1]=(-128+int(n)*8)*256;
        const auto amount=render::walker_deployment(transitioning,deployment_ground);
        close(amount,n/13.);
        auto taking_off=transitioning;taking_off.vehicle=simulation::ArenaVehicle::taking_off;
        require(render::walker_deployment(taking_off,deployment_ground)==amount,"takeoff deployment differs from landing");
        auto raised=transitioning;deployment_ground.elevations.fill(100);raised.position[1]-=100*256;
        require(render::walker_deployment(raised,deployment_ground)==amount,"terrain shifted transformation phase");
        deployment_ground={};
        const auto base=render::walker_model(walking,0,trig,0);
        const auto deployed=render::deploying_walker_model(base,amount);
        for(const auto& vertex:deployed.vertices)require(vertex.y<=24,"deploying leg went below standing floor");
        if(n==13) require(deployed.vertices==base.vertices,"full deployment changed walker endpoint");
        if(n==0) for(const auto& vertex:deployed.vertices)
            require(vertex.x==0 && vertex.y==-8 && vertex.z==0,"stowed walker did not retract");
    }
    require(render::walker_deployment(walking,deployment_ground)==1,"ground walker was retracted");
    auto flying=walking;flying.vehicle=simulation::ArenaVehicle::flight;
    require(render::walker_deployment(flying,deployment_ground)==0,"flight had deployed walker");
    const auto native_marker=marker();
    require(render::folding_ship_model(native_marker,0).vertices==native_marker.vertices,"fold altered flying endpoint");
    for(const auto& vertex:render::folding_ship_model(native_marker,1).vertices)
        require(vertex.x==0 && vertex.y==0 && vertex.z==0,"flight shell did not retract");
    require(render::folding_ship_model(native_marker,.5).vertices!=native_marker.vertices,"ship has no intermediate fold");
    const auto animation_base=render::walker_model(walking,0,trig,0);
    auto animated=animation_base;
    animated.frames.push_back({{},animation_base.vertices,animation_base.word_coordinates});
    animated.frames.push_back(animated.frames[0]);
    animated.frames[1].vertices[0].x-=20;
    const auto folded=render::folding_ship_model(animated,.9);
    for(unsigned frame=0;frame<2;++frame) {
        auto source_frame=animation_base;source_frame.vertices=animated.frames[frame].vertices;
        require(folded.frames[frame].vertices==render::folding_ship_model(source_frame,.9).vertices,
            "native animated vertices ignored shell folding");
    }
    render::Framebuffer unfolded_image(224,192),folded_image(224,192);
    const std::array unfolded_actor{render::all_range_pilot_instance(animated,1,walking)};
    const std::array folded_actor{render::all_range_pilot_instance(folded,1,walking)};
    render::draw_all_range_view(render::prepare_all_range_view(walking,unfolded_actor,trig),unfolded_image);
    render::draw_all_range_view(render::prepare_all_range_view(walking,folded_actor,trig),folded_image);
    const auto lit=[](const auto& image){return std::count_if(image.pixels().begin(),image.pixels().end(),[](auto c){return c!=0;});};
    require(lit(unfolded_image)>20 && lit(folded_image)<lit(unfolded_image)/2,
        "rendered frame geometry did not retract with deployment");
    require(animated.frames[0].vertices==animation_base.vertices,"folding mutated shared native frame");

    rejects([&]{static_cast<void>(render::folding_ship_model(native_marker,-.1));});
    rejects([&]{static_cast<void>(render::deploying_walker_model(native_marker,std::numeric_limits<double>::infinity()));});
    const auto stride0=render::walker_model(walking,0,trig,0);
    const auto stride2=render::walker_model(walking,2,trig,0);
    require(stride0.vertices!=stride2.vertices,"walking mesh has no animated stride");
    require(std::equal(stride0.vertices.begin(),stride0.vertices.begin()+8,stride2.vertices.begin()),"stride moved the torso");
    require(render::walker_model(walking,2,trig,1).colour_words!=stride2.colour_words,"pilot walker colors are identical");
    require(walking==before_walking,"model preparation mutated physics");
    render::Framebuffer gait0(224,192),gait2(224,192);
    const std::array frame0{render::all_range_pilot_instance(stride0,1,walking)};
    const std::array frame2{render::all_range_pilot_instance(stride2,1,walking)};
    render::draw_all_range_view(render::prepare_all_range_view(walking,frame0,trig),gait0);
    render::draw_all_range_view(render::prepare_all_range_view(walking,frame2,trig),gait2);
    require(gait0.pixels()!=gait2.pixels(),"walker stride is not visible in the chase view");
    for(unsigned tick=0;tick<32;++tick) {
        const auto mesh=render::walker_model(walking,tick,trig,0);
        for(unsigned foot:{24U,48U}) {
            int bottom=-100;
            for(unsigned vertex=foot;vertex<foot+8;++vertex)bottom=std::max(bottom,mesh.vertices[vertex].y);
            require(bottom<=24 && bottom>=16,"walking foot penetrated floor or exceeded lift");
        }
        require(mesh.vertices==render::walker_model(walking,tick+8,trig,0).vertices,"stride cycle is not deterministic");
    }
    walking.speed=0;
    require(render::walker_model(walking,0,trig,0).vertices==render::walker_model(walking,2,trig,0).vertices,"idle walker kept stepping");
    for(unsigned tick=0;tick<16;++tick) {
        const auto idle=render::walker_model(walking,tick,trig,0);
        const auto right=render::walker_model(walking,tick,trig,0,1024);
        const auto left=render::walker_model(walking,tick,trig,0,-1024);
        require(std::equal(idle.vertices.begin(),idle.vertices.begin()+8,right.vertices.begin())
            && std::equal(idle.vertices.begin()+56,idle.vertices.end(),right.vertices.begin()+56),"turn gait moved chassis or weapon");
        require(right.vertices==render::walker_model(walking,tick+8,trig,0,1024).vertices,"turn cycle is not deterministic");
        for(unsigned foot:{24U,48U}) {
            int bottom=-100,right_z=0,left_z=0;
            for(unsigned vertex=foot;vertex<foot+8;++vertex) {
                bottom=std::max(bottom,right.vertices[vertex].y);right_z+=right.vertices[vertex].z;left_z+=left.vertices[vertex].z;
            }
            require(bottom>=20 && bottom<=24 && right_z==-left_z,"turning foot lift or direction incorrect");
        }
        if(tick%8==2)require(right.vertices!=idle.vertices && right.vertices!=left.vertices,"turn-in-place feet stayed static");
    }
    auto inactive=walking;inactive.active=false;
    require(render::walker_model(inactive,2,trig,0,1024).vertices==render::walker_model(inactive,2,trig,0).vertices,"inactive walker kept turning");
    auto moving=walking;moving.speed=8*256;
    require(render::walker_model(moving,2,trig,0,1024).vertices==render::walker_model(moving,2,trig,0).vertices,"turn gait changed forward walking");
    rejects([&]{static_cast<void>(render::walker_model(walking,2,trig,0,1025));});
    walking.pitch=-4096;const auto aimed=render::walker_model(walking,2,trig,0);
    walking.pitch=4096;const auto lowered=render::walker_model(walking,2,trig,0);
    require(std::equal(aimed.vertices.begin(),aimed.vertices.end()-8,lowered.vertices.begin()),"gun aim moved feet or torso");
    int up_y=0,down_y=0;
    for(unsigned i=56;i<64;++i){up_y+=aimed.vertices[i].y;down_y+=lowered.vertices[i].y;}
    require(up_y<down_y,"gun barrel does not follow vertical aim");
    rejects([&]{static_cast<void>(render::walker_model(walking,0,trig,2));});
    for (unsigned yaw : {0U,8192U,16384U,32768U,49152U,65535U}) {
        for (int pitch : {-8192,0,8192}) {
            auto pilot=flight.state().pilots[0];
            pilot.yaw=static_cast<std::uint16_t>(yaw);
            pilot.pitch=static_cast<std::int16_t>(pitch);
            pilot.bank=4096;
            const std::array actors{render::all_range_pilot_instance(shape,1,pilot)};
            const auto view=render::prepare_all_range_view(pilot,actors,trig);
            close(pose(view,1).x,0); close(pose(view,1).y,48); close(pose(view,1).z,420);
            for (unsigned a=0;a<3;++a) for (unsigned b=0;b<3;++b) {
                double dot=0;
                for (unsigned i=0;i<3;++i) dot+=view.axes[a][i]*view.axes[b][i];
                close(dot,a==b?1:0);
            }
        }
    }
    for(int elevation:{-8192,0,8192}) {
        auto walker=flight.state().pilots[0];walker.vehicle=simulation::ArenaVehicle::walker;
        walker.position[1]=-24*256;walker.pitch=static_cast<std::int16_t>(elevation);
        const auto view=render::prepare_all_range_view(walker,{},trig);
        close(view.camera[1],-72);close(view.axes[2][1],0);
    }
    auto state=flight.state(); state.pilots[1].yaw=32768;
    flight.restore(state);
    std::vector actors{
        render::all_range_pilot_instance(shape,1,state.pilots[0]),
        render::all_range_pilot_instance(shape,2,state.pilots[1]),
        render::AllRangeInstance{&shape,3,{0,-128*256,1000*256}},
        render::AllRangeInstance{&shape,4,{0,-128*256,-1000*256}}};
    const auto p1=render::prepare_all_range_view(state.pilots[0],actors,trig);
    const auto p2=render::prepare_all_range_view(state.pilots[1],actors,trig);
    require(pose(p1,3).z>0 && pose(p2,3).z<0, "P2 reused P1 visibility");
    require(pose(p1,4).z<0 && pose(p2,4).z>0, "rear actor lost for opposing camera");
    render::Framebuffer first(224,192),second(224,192);
    render::draw_all_range_view(p1,first); render::draw_all_range_view(p2,second);
    require(std::count_if(first.pixels().begin(),first.pixels().end(),[](auto p){return p!=0;})>50,
        "P1 scene is blank");
    require(std::count_if(second.pixels().begin(),second.pixels().end(),[](auto p){return p!=0;})>50,
        "P2 scene is blank");
    const auto pixels=first.pixels();
    auto turned=state.pilots[1]; turned.yaw=12000; turned.pitch=-2000;
    render::draw_all_range_view(render::prepare_all_range_view(turned,actors,trig),second);
    require(first.pixels()==pixels, "drawing P2 changed P1 target");
    require(flight.state()==state, "rendering changed simulation state");
    std::reverse(actors.begin(),actors.end());
    render::draw_all_range_view(render::prepare_all_range_view(state.pilots[0],actors,trig),first);
    require(first.pixels()==pixels, "actor storage order changed scene");
    auto invalid=actors; invalid[0].id=invalid[1].id;
    rejects([&]{static_cast<void>(render::prepare_all_range_view(state.pilots[0],invalid,trig));});
    invalid=actors;invalid[0].shape=nullptr;
    rejects([&]{static_cast<void>(render::prepare_all_range_view(state.pilots[0],invalid,trig));});
    invalid=actors;invalid[0].scale=0;
    rejects([&]{static_cast<void>(render::prepare_all_range_view(state.pilots[0],invalid,trig));});
    render::Framebuffer wrong(225,192);
    rejects([&]{render::draw_all_range_view(p1,wrong);});
    rejects([&]{static_cast<void>(render::prepare_all_range_view(state.pilots[0],actors,{}));});
}

void native_capture(const char* path, const char* output) {
    std::ifstream file(path,std::ios::binary);
    require(bool(file),"cannot open supplied asset companion");
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};
    require(bytes.size()>=12,"truncated asset companion");
    const auto manifest=std::uint32_t(bytes[8]) | (std::uint32_t(bytes[9])<<8)
        | (std::uint32_t(bytes[10])<<16) | (std::uint32_t(bytes[11])<<24);
    auto bundle=assets::decode_runtime_bundle(bytes,manifest);
    const assets::RomImage rom{std::move(bundle.starfox_ex_rom)};
    const auto symbols=assets::SymbolMap::parse(bundle.starfox_ex_symbols);
    const auto trig=simulation::TrigTables::load(rom,symbols);
    checks(trig);
    const assets::ShapeDecoder decoder{rom,symbols};
    const auto ship=decoder.decode_by_name(symbols,"P1SHPARWING");
    auto landmark=marker();
    simulation::AllRangeFlight flight;
    for (int bank : {-4096,0,4096}) {
        auto pilot=flight.state().pilots[0];pilot.bank=static_cast<std::int16_t>(bank);
        const std::array own{render::all_range_pilot_instance(ship,1,pilot)};
        render::Framebuffer framed(224,192);
        render::draw_all_range_view(render::prepare_all_range_view(pilot,own,trig),framed);
        require(std::all_of(framed.pixels().end()-224,framed.pixels().end(),[](auto p){return p==0;}),
            "banked native ship is clipped by lower view edge");
    }
    auto state=flight.state();state.pilots[1].yaw=32768;
    flight.restore(state);
    std::filesystem::create_directories(output);
    for (unsigned tick=0;tick<=140;++tick) {
        if (tick==0 || tick==40 || tick==80 || tick==140) {
            std::vector actors{
                render::all_range_pilot_instance(ship,1,flight.state().pilots[0]),
                render::all_range_pilot_instance(ship,2,flight.state().pilots[1])};
            for (unsigned i=0;i<8;++i) {
                const auto angle=static_cast<std::uint16_t>(i*8192);
                actors.push_back({&landmark,10+i,
                    {trig.sin_q15(angle)*8,-128*256,trig.cos_q15(angle)*8}});
            }
            render::Framebuffer split(448,192);
            for (unsigned player=0;player<2;++player) {
                render::Framebuffer target(224,192);
                render::draw_all_range_view(render::prepare_all_range_view(
                    flight.state().pilots[player],actors,trig),target);
                const auto lit=std::count_if(target.pixels().begin(),target.pixels().end(),[](auto p){return p!=0;});
                require(lit>20,"native ship view is blank");
                for (unsigned row=0;row<192;++row)
                    std::copy_n(target.pixels().begin()+row*224,224,
                        split.pixels().begin()+row*448+player*224);
                std::cout<<"tick="<<tick<<" player="<<player+1<<" visible_pixels="<<lit<<'\n';
            }
            render::write_bmp(split,std::filesystem::path(output)/("split-"+std::to_string(tick)+".bmp"));
        }
        std::array<simulation::AllRangeControls,2> controls{};
        controls[0].yaw=1;controls[1].yaw=-1;
        controls[0].boost=tick<15;controls[1].brake=tick<25;
        flight.tick(controls,trig);
    }
    std::cout<<"native all-range split-view capture passed (diagnostic palette; no combat or UI)\n";
}
}

void tank_model_checks(const simulation::TrigTables& trig,const char* capture) {
    simulation::DockSite site{{20,simulation::DockBodyKind::tank,100}};site.half_extent={48,32,48};
    const auto neutral=render::dockable_tank_model(site,0,false);
    require(neutral.vertices.size()<256 && neutral.faces.size()>100,"tank mesh missing or oversized");
    for(unsigned yaw=0;yaw<65536;yaw+=4096)for(int pitch:{-8192,0,4096}){
        const auto mesh=render::dockable_tank_model(site,1,false,yaw,pitch);
        for(auto v:mesh.vertices)require(std::hypot(double(v.x),double(v.z))<=48.5 && std::abs(v.y)<=32,"tank mesh outside conservative hull");
        for(const auto& f:mesh.faces){require(f.visibility_index>=0 && f.visibility_index<mesh.visibilities.size(),"invalid tank face visibility");
            for(auto i:f.vertex_indices)require(i<mesh.vertices.size(),"invalid tank vertex index");}
    }
    require(neutral.vertices!=render::dockable_tank_model(site,0,false,16384).vertices,"turret did not articulate");
    require(neutral.vertices==render::dockable_tank_model(site,2,true).vertices,"damage changed collision silhouette");
    if(!capture)return;
    render::Framebuffer sheet(448,384);
    for(unsigned n=0;n<4;++n){
        auto mesh=render::dockable_tank_model(site,n%3,n==3,n*8192,n==2?-8192:0);
        simulation::AllRangePilot body;body.position={0,0,0};body.yaw=8192+n*16384;
        auto actor=render::all_range_pilot_instance(mesh,2000,body);actor.scale=2;
        simulation::AllRangePilot observer;observer.pitch=4096;
        auto view=render::prepare_all_range_view(observer,std::array{actor},trig);
        const auto& matrix=view.draws.front().pose.rotation_matrix;
        const auto depth=[&](const assets::Face& f){double sum=0;for(auto i:f.vertex_indices){const auto v=mesh.vertices[i];sum+=v.x*matrix[2]+v.y*matrix[5]+v.z*matrix[8];}return sum;};
        std::stable_sort(mesh.faces.begin(),mesh.faces.end(),[&](const auto& a,const auto& b){return depth(a)>depth(b);});
        render::Framebuffer target(224,192);render::draw_all_range_view(view,target);
        require(std::count_if(target.pixels().begin(),target.pixels().end(),[](auto p){return p!=0;})>100,"tank view blank");
        for(unsigned row=0;row<192;++row)std::copy_n(target.pixels().begin()+row*224,224,sheet.pixels().begin()+(row+(n/2)*192)*448+(n%2)*224);
    }
    render::write_bmp(sheet,capture);
}
int main(int argc,char** argv) try {
    if (argc!=1 && argc!=3) throw std::invalid_argument("usage: all_range_view_tests [ASSETS.BIN OUTPUT_DIRECTORY | --terrain NEW.bmp | --interior NEW.bmp]");
    const bool tank_only=argc==3 && std::string_view{argv[1]}=="--tank";
    tank_model_checks(test_trig(),tank_only?argv[2]:nullptr);
    const bool terrain_only=argc==3 && std::string_view{argv[1]}=="--terrain";
    const bool interior_only=argc==3 && std::string_view{argv[1]}=="--interior";
    checks(test_trig(),terrain_only?argv[2]:nullptr);
    interior_camera_checks(test_trig(),interior_only?argv[2]:nullptr);
    if (argc==3 && !terrain_only && !interior_only && !tank_only) native_capture(argv[1],argv[2]);
    std::cout<<"all-range view checks passed\n";
    return 0;
} catch(const std::exception& error) { std::cerr<<error.what()<<'\n';return 1; }
