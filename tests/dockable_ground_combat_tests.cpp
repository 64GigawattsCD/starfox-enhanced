#include "starfox/simulation/arena_save.hpp"
#include <cmath>
#include "starfox/render/dockable_tank_model.hpp"
#include "starfox/render/arena_presentation.hpp"
#include <fstream>
#include <filesystem>
#include <iterator>
#include <iostream>
#include <numbers>
using namespace starfox::simulation;
#define check(ok) do {if(!(ok))throw std::runtime_error("mech combat check at line " + std::to_string(__LINE__));} while(false)
template<class F>void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}check(caught);}
DockPoint q(int x,int y,int z){return {x*256,y*256,z*256};}
TrigTables trig_fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i){auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));bytes[512+i*2]=bits;bytes[513+i*2]=bits>>8;}
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}

ArenaGroundController controller(const ArenaCombatState& state) {
    ArenaGroundController c{DockableWorld(state.mechs->sites,state.flight.interior,state.mechs->spawn),state.flight.terrain};
    c.load_state(state.mechs->controller);return c;
}
int main(int argc,char** argv) {
    if(argc==2){
        std::ifstream file(argv[1],std::ios::binary);check(file.good());
        std::vector<std::uint8_t> old{std::istreambuf_iterator<char>(file),{}};check(old.size()>24);
        std::uint32_t manifest=0;for(unsigned i=0;i<4;++i)manifest|=std::uint32_t(old[16+i])<<(8*i);
        check(old[8]==10);check(encode_arena_save(decode_arena_save(old,manifest,true),manifest)==old);
        std::cout<<"legacy mech save bytes preserved="<<old.size()<<'\n';
    }
    const auto trig=trig_fixture();
    DockSite a{{10,DockBodyKind::mech,100}},b{{20,DockBodyKind::tank,24}};
    a.position={-48,-104,-1400};a.half_extent={32,104,32};a.socket_offset={0,-112,0};a.egress_offset={0,-224,0};a.capture_half_extent=48;
    b.position={48,-32,-1400};b.half_extent={48,32,48};b.socket_offset={0,-40,0};b.egress_offset={0,-128,0};b.capture_half_extent=48;
    const std::array<DockPoint,2> entry{q(-48,-256,-1400),q(48,-112,-1400)};
    ArenaCombat game{{},{},std::nullopt,{},false,{a,b},entry};
    check(!game.occupied_body_kind(0) && !game.occupied_body_kind(2));
    std::array<AllRangeControls,2> input{};input[0].transform=input[1].transform=true;
    game.tick(input,{},trig,false,{10,20});
    check(controller(game.state()).world().ownership().cores[0].body==10);
    check(controller(game.state()).world().ownership().cores[1].body==20);
    check(game.occupied_body_kind(0)==DockBodyKind::mech);
    check(game.occupied_body_kind(1)==DockBodyKind::tank);
    check(game.state().flight.pilots[1].position[1]==-72*256);
    input={};input[0].brake=input[1].brake=true;
    std::array<ArenaTurretControls,2> aim{};aim[1].elevation=-1;
    for(unsigned n=0;n<4;++n)game.tick(input,{},trig,false,{},aim);
    check(game.state().flight.pilots[1].pitch==-1536);
    const auto bytes=encode_arena_save(game.state(),123);check(bytes[8]==11);
    ArenaCombat resumed;resumed.restore(std::get<ArenaCombatState>(decode_arena_save(bytes,123,true)));
    check(encode_arena_save(resumed.state(),123)==bytes);
    game.tick(input,{true,true},trig,true,{},aim);check(game.state()==resumed.state());
    for(unsigned n=0;n<160 && !game.state().clear_tick;++n){
        game.tick(input,{true,true},trig);resumed.tick(input,{true,true},trig);
        check(game.state()==resumed.state());
    }
    check(game.state().clear_tick && game.state().damage_dealt[0] && game.state().damage_dealt[1]);
    std::cout<<"mixed boss damage="<<game.state().damage_dealt[0]<<","<<game.state().damage_dealt[1]<<'\n';
    ArenaCombat steering;steering.restore(std::get<ArenaCombatState>(decode_arena_save(bytes,123,true)));
    starfox::render::ArenaPresentation presentation;
    presentation.observe(steering.state().flight,&steering.state());
    aim={};aim[1].yaw=1;steering.tick(input,{},trig,false,{},aim);
    presentation.observe(steering.state().flight,&steering.state(),0,false,&steering.motions());
    const auto mid=presentation.sample(.5);
    check(mid.mechs[1].blended && mid.mechs[1].yaw==0 && mid.mechs[1].aim_yaw==512);
    check(mid.flight.pilots[1].yaw==512 && mid.flight.pilots[1].pitch==-1536);
    check(mid.flight.pilots[1].position[1]==mid.mechs[1].position[1]-40*256);
    check(presentation.sample(0).mechs[1].aim_yaw==0);
    check(presentation.sample(1).mechs[1].aim_yaw==1024);

    auto c=controller(steering.state());check(c.drive(1).hull_yaw==0 && c.drive(1).aim_yaw==1024);
    input[1].yaw=1;steering.tick(input,{false,true},trig);
    c=controller(steering.state());check(c.drive(1).hull_yaw!=0 && c.drive(1).aim_yaw==1024);
    check(steering.state().flight.pilots[1].yaw==1024);
    bool aimed=false;for(const auto& shot:steering.state().shots)if(shot.life && shot.owner==1 && shot.velocity[0]>0 && shot.velocity[1]<0)aimed=true;
    check(aimed);
    // Compare the emitted shot origin with the articulated mesh barrel end.
    const auto mesh=starfox::render::dockable_tank_model(b,2,false,static_cast<std::uint16_t>(c.drive(1).aim_yaw-c.drive(1).hull_yaw),c.drive(1).pitch);
    const auto gun=mesh.vertices.size()-16;
    double tip_x=0,tip_y=0,tip_z=0;
    for(unsigned i=4;i<8;++i){tip_x+=mesh.vertices[gun+i].x/4.;tip_y+=mesh.vertices[gun+i].y/4.;tip_z+=mesh.vertices[gun+i].z/4.;}
    const double angle=c.drive(1).hull_yaw*(2*std::numbers::pi/65536);
    const auto body=c.world().body_positions()[1];
    const std::array<double,3> tip{body[0]+256*(tip_x*std::cos(angle)+tip_z*std::sin(angle)),body[1]+256*tip_y,body[2]+256*(tip_z*std::cos(angle)-tip_x*std::sin(angle))};
    for(const auto& shot:steering.state().shots)if(shot.life && shot.owner==1){
        for(unsigned axis=0;axis<3;++axis)check(std::abs(double(shot.position[axis]-shot.velocity[axis])-tip[axis])<2*256);
        check(shot.position[1]-shot.velocity[1]!=steering.state().flight.pilots[1].position[1]);
    }

    if(argc==4 && std::string_view(argv[1])=="--export") {
        check(!std::filesystem::exists(argv[2]));
        const auto fixture=encode_arena_save(steering.state(),static_cast<std::uint32_t>(std::stoul(argv[3])));
        std::ofstream output(argv[2],std::ios::binary);output.write(reinterpret_cast<const char*>(fixture.data()),fixture.size());
        output.close();check(bool(output));
    }

    // Returning owner shots still hit the hull; only outward departures escape.
    {
        ArenaCombat returning;auto state=steering.state();state.shots={};state.boss_delay=20;
        state.shots[0]={q(48,-32,-1500),q(0,0,100),5,1};returning.restore(state);
        returning.tick(input,{},trig);check(!returning.state().shots[0].life);
    }
    // A nearby wall must stop the barrel shot after it leaves its own envelope.
    {
        ArenaInterior wall{{{1,{0,-200,-1320},{100,0,-1310}}}};
        ArenaCombat blocked{{},wall,std::nullopt,{},false,{a,b},entry};
        std::array<AllRangeControls,2> controls{};controls[0].transform=controls[1].transform=true;
        blocked.tick(controls,{},trig,false,{10,20});controls={};controls[0].brake=controls[1].brake=true;
        blocked.tick(controls,{false,true},trig);
        check(blocked.state().shots_fired[1]==1);
        for(const auto& shot:blocked.state().shots)check(!shot.life || shot.owner!=1);
    }
    // Ground weapons must hit even flat terrain when depressed below the hull.
    {
        ArenaCombat down{{},{},std::nullopt,{},false,{a,b},entry};
        std::array<AllRangeControls,2> controls{};controls[0].transform=controls[1].transform=true;
        down.tick(controls,{},trig,false,{10,20});controls={};controls[0].brake=controls[1].brake=true;
        std::array<ArenaTurretControls,2> depression{};depression[1].elevation=1;
        for(unsigned n=0;n<11;++n)down.tick(controls,{},trig,false,{},depression);
        down.tick(controls,{false,true},trig);
        check(down.state().shots_fired[1]==1);
        for(const auto& shot:down.state().shots)check(!shot.life || shot.owner!=1);
    }
    input[1].yaw=0;
    for(unsigned n=0;n<2;++n){
        auto state=steering.state();state.shots={};state.boss_delay=20;
        state.shots[0]={q(48,-32,-1500),q(0,0,100),1,2};steering.restore(state);steering.tick(input,{},trig);
        check(steering.state().health[1]==100);
    }
    steering.tick(input,{},trig);
    c=controller(steering.state());check(c.world().ownership().bodies[1].health==0);
    check(!c.world().ownership().cores[1].body && c.world().ownership().cores[0].body==10);
    for(std::size_t n=0;n<bytes.size();++n)rejects([&]{decode_arena_save(std::span(bytes).first(n),123,true);});
    auto bad=resumed.state();bad.mechs->sites[1].body.kind=DockBodyKind::mech;
    rejects([&]{resumed.restore(bad);});check(resumed.state()==game.state());
    // Interpolated tracks must stay above a peak anywhere under the footprint.
    ArenaTerrain hill;hill.elevations[3*9+4]=128;
    auto tank=b;tank.body.maximum_health=100;tank.position={0,-160,-1024};
    const std::array<DockPoint,2> hill_entry{q(0,-240,-1024),q(256,-300,-1024)};
    ArenaCombat slope{hill,{},std::nullopt,{},false,{tank},hill_entry};
    input={};input[0].transform=true;slope.tick(input,{},trig,false,{20,0});
    starfox::render::ArenaPresentation sloped;
    sloped.observe(slope.state().flight,&slope.state());
    input={};input[0].pitch=-1;
    unsigned smooth=0;
    for(unsigned n=0;n<12;++n){
        slope.tick(input,{},trig);
        sloped.observe(slope.state().flight,&slope.state(),0,false,&slope.motions());
        const auto before=slope.state();
        for(double alpha:{0.,.25,.5,.75,1.}){
            const auto view=sloped.sample(alpha);const auto& body=view.mechs.front();
            check(body.position[1]==tank_support_y(hill,body.position,tank.half_extent)-32*256);
            check(view.flight.pilots[0].position[1]==body.position[1]-40*256);
            smooth+=body.blended;
        }
        check(before==slope.state());
    }
    check(smooth>20);
    std::cout<<"mixed combat/save checks passed\n";
}
