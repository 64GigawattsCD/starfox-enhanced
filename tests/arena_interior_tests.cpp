#include "starfox/simulation/arena_interior.hpp"
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace starfox::simulation;
namespace {
using Point=std::array<std::int32_t,3>;
Point q(int x,int y,int z){return {x*256,y*256,z*256};}
void require(bool yes,const char* message){if(!yes)throw std::runtime_error(message);}
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}require(bad,"invalid interior accepted");}
void movement_checks() {
    const auto body=q(24,24,24);
    ArenaInterior room{{{1,{0,-1000,-1000},{1,1000,1000}}}};
    const auto start=q(-100,-24,-50),desired=q(100,-24,200);
    const auto slide=room.move(start,desired,body);
    require(slide.position==q(-24,-24,200) && slide.blocked==std::array<bool,3>{true,false,false},
        "wall slide discarded tangential travel");
    require(slide.path_size==2 && slide.path[0]==q(-24,-24,45) && slide.path[1]==slide.position,
        "wall slide did not retain its actual path");
    const auto away=room.move(slide.position,q(-50,-24,250),body);
    require(away.position==q(-50,-24,250) && away.blocked==std::array<bool,3>{},"contact persisted after moving away");
    const auto along=room.move(slide.position,q(-24,-24,300),body);
    require(along.position==q(-24,-24,300) && along.blocked==std::array<bool,3>{},"body stuck while moving along wall");
    room.solids.push_back({2,{-1000,-1000,100},{1000,1000,101}});
    const auto corner=room.move(start,desired,body);
    require(corner.position==q(-24,-24,76) && corner.blocked==std::array<bool,3>{true,false,true},
        "second wall failed to stop tangential motion");
    room.solids.push_back({3,{-1000,-160,-1000},{1000,-128,1000}});
    const auto ceiling=room.move(q(-100,-24,-100),q(100,-200,200),body);
    require(ceiling.position==q(-24,-104,76) && ceiling.blocked==std::array<bool,3>{true,true,true},
        "three-axis response entered a ceiling or corner");
    const auto unchanged=room;
    std::reverse(room.solids.begin(),room.solids.end());
    require(room.move(q(-100,-24,-100),q(100,-200,200),body)==ceiling,"solid reorder changed movement path");
    rejects([&]{static_cast<void>(room.move(q(0,-24,0),q(-100,-24,0),body));});
    const auto still=room.move(start,start,body);
    require(still.position==start && still.path_size==1 && still.blocked==std::array<bool,3>{},"stationary body acquired motion");
    require(ArenaInterior{}.move(start,desired,body).position==desired,"empty room changed movement");
    ArenaInterior tied{{{8,{0,-1000,-1000},{1,1000,1000}},
        {4,{-1000,0,-1000},{1000,1,1000}},{12,{-1000,-1000,0},{1000,1000,1}}}};
    const auto tie=tied.move(q(-100,-100,-100),q(100,100,100));
    require(tie.position==q(0,0,0) && tie.blocked==std::array<bool,3>{true,true,true} && tie.path_size<=4,
        "equal-time surfaces did not terminate at their corner");
    // Both independent lanes retain full travel through the walker doorway.
    ArenaInterior door{{{1,{-512,-256,100},{-32,0,116}},
        {2,{32,-256,100},{512,0,116}},{3,{-32,-256,100},{32,-80,116}}}};
    const auto p1=door.move(q(-4,-24,0),q(-4,-24,200),body);
    const auto p2=door.move(q(4,-24,200),q(4,-24,0),body);
    require(p1.position==q(-4,-24,200) && p2.position==q(4,-24,0),"two doorway lanes obstructed each other");
    require(door.move(q(0,-128,0),q(0,-128,200),body).position==q(0,-128,76),"low lintel admitted flight-height movement");
    // Check each returned polyline segment, not just its free endpoint: an
    // endpoint-only check could miss a path tunneling through a pillar.
    ArenaInterior maze{{{10,{-200,-256,-300},{-160,0,300}},
        {11,{100,-256,-500},{140,0,200}},{12,{-400,-256,400},{500,0,440}},
        {13,{300,-256,-200},{340,0,500}}}};
    for(int i=0;i<180;++i) {
        const auto from=q(-800,-24,-800),to=q(-500+(i*137)%1400,-24,-600+(i*193)%1500);
        const auto moved=maze.move(from,to,body);
        require(moved.path_size>=1 && moved.path_size<=4 && moved.path[moved.path_size-1]==moved.position,
            "invalid bounded movement path");
        auto point=from;
        for(unsigned n=0;n<moved.path_size;++n) {
            require(!maze.sweep(point,moved.path[n],body,ArenaContactMode::enter),"movement path crossed a solid");
            point=moved.path[n];
        }
        auto reversed=maze;std::reverse(reversed.solids.begin(),reversed.solids.end());
        require(reversed.move(from,to,body)==moved,"maze storage order changed collision response");
    }
    // The exact diagonal clears this corner by a fraction of one Q8 unit.
    // Rounding the later contact toward the start can bend its stored segment
    // through the earlier box, even though the rounded endpoint is outside.
    for(int sign:{1,-1}) {
        ArenaInterior narrow=sign==1?ArenaInterior{{{1,{5,-100,-100},{6,100,100}},
            {2,{4,-100,-100},{5,4,100}}}}:ArenaInterior{{{1,{-6,-100,-100},{-5,100,100}},
            {2,{-5,-4,-100},{-4,100,100}}}};
        Point origin{0,-sign,0},target{sign*2560,sign*2562,0};
        const auto moved=narrow.move(origin,target);
        auto point=origin;
        for(unsigned n=0;n<moved.path_size;++n) {
            require(!narrow.sweep(point,moved.path[n],{},ArenaContactMode::enter),"rounded contact path cut through a nearby corner");
            point=moved.path[n];
        }
        require(moved.position==Point{sign*1280,sign*2562,0},"near-corner rounding lost safe sliding travel");
    }
    // Repeated small moves preserve wall clearance without epsilon drift.
    auto position=q(-30,-24,-500);
    for(unsigned step=0;step<1000;++step) {
        auto target=position;target[0]+=2*256;target[2]+=100;
        position=unchanged.move(position,target,body).position;
        require(position[0]<=-24*256 && !unchanged.sweep(position,position,body,ArenaContactMode::enter),
            "repeated wall pressure drifted inside geometry");
    }
}
void checks() {
    movement_checks();
    ArenaInterior wall{{{7,{0,-256,-100},{1,0,100}}}};
    const auto forward=wall.sweep(q(-100,-24,0),q(100,-24,0));
    require(forward && forward->id==7 && forward->position==q(0,-24,0)
        && forward->numerator*2==forward->denominator && forward->normal[0]==-1,"thin wall sweep tunneled");
    const auto backward=wall.sweep(q(100,-24,0),q(-100,-24,0));
    require(backward && backward->position==q(1,-24,0) && backward->normal[0]==1,"reverse sweep picked wrong wall face");
    require(!wall.sweep(q(-100,1,0),q(100,1,0)),"shot outside solid was blocked");
    require(wall.sweep(q(-100,0,0),q(100,0,0)).has_value(),"closed contact lost a grazing shot");
    require(!wall.sweep(q(-100,0,0),q(100,0,0),{},ArenaContactMode::enter),"parallel boundary prevented sliding");
    require(!wall.sweep(q(0,-24,0),q(-10,-24,0),{},ArenaContactMode::enter),"wall blocked moving away");
    const auto inward=wall.sweep(q(0,-24,0),q(10,-24,0),{},ArenaContactMode::enter);
    require(inward && inward->numerator==0 && inward->normal[0]==-1 && !inward->starts_inside,"touching wall permitted inward motion");
    require(!wall.sweep(q(-10,-24,0),q(0,-24,0),{},ArenaContactMode::enter),"arrival at wall counted as penetration");
    require(wall.sweep(q(-10,-24,0),q(0,-24,0)).has_value(),"endpoint shot contact was lost");
    const auto touching=wall.sweep(q(0,-24,0),q(0,-24,0));
    require(touching && !touching->starts_inside && touching->normal[0]==-1,"stationary surface classification wrong");
    const Point inside{128,-24*256,0};
    const auto embedded=wall.sweep(inside,inside,{},ArenaContactMode::enter);
    require(embedded && embedded->starts_inside && embedded->numerator==0,"embedded body was not reported");
    const auto clearance=wall.sweep(q(-100,-24,0),q(100,-24,0),q(24,24,24),ArenaContactMode::enter);
    require(clearance && clearance->position[0]==-24*256,"body clearance ignored expanded wall");
    ArenaInterior corner{{{9,{0,-100,0},{100,100,100}}}};
    const auto hit_corner=corner.sweep(q(-100,0,-100),q(100,0,100));
    require(hit_corner && hit_corner->normal==std::array<std::int8_t,3>{-1,0,-1},"corner lost simultaneous contact axes");
    ArenaInterior ties{{{20,{0,-100,-100},{1,100,100}},{3,{0,-100,-100},{2,100,100}}}};
    const auto a=ties.sweep(q(-100,0,0),q(100,0,0));std::reverse(ties.solids.begin(),ties.solids.end());
    require(a && a->id==3 && a==ties.sweep(q(-100,0,0),q(100,0,0)),"storage order changed equal-time contact");
    ties.solids[0].minimum[0]=1;ties.solids[0].maximum[0]=2;
    require(ties.sweep(q(-100,0,0),q(100,0,0))->id==20,"stable ID overrode an earlier hit");
    // A low doorway: both walker lanes fit, the flight-height lane hits its
    // lintel, and a body too close to a jamb is stopped before passing through.
    ArenaInterior doorway{{{1,{-512,-256,100},{-32,0,116}},
        {2,{32,-256,100},{512,0,116}},{3,{-32,-256,100},{32,-80,116}}}};
    for(int lane:{-4,4})require(!doorway.sweep(q(lane,-24,0),q(lane,-24,200),q(24,24,24),ArenaContactMode::enter),
        "walker lane failed doorway clearance");
    const auto flying=doorway.sweep(q(0,-128,0),q(0,-128,200),q(24,24,24),ArenaContactMode::enter);
    require(flying && flying->id==3 && flying->position[2]==76*256,"low doorway did not stop flight-height body");
    require(doorway.sweep(q(9,-24,0),q(9,-24,200),q(24,24,24),ArenaContactMode::enter)->id==2,"door jamb missed body edge");
    require(!doorway.sweep(q(0,-24,0),q(0,-24,200)),"low shot could not pass doorway");
    require(doorway.sweep(q(100,-24,0),q(100,-24,200))->id==2,"wall failed projectile occlusion");
    // Dense independent occupancy samples detect false-negative sweeps across
    // many sloped paths; returned fractions also must be on the actual solid.
    ArenaInterior box{{{5,{-25,-60,-35},{35,-10,45}}}};
    unsigned sampled_hits=0;
    for(int i=0;i<160;++i) {
        const auto from=q(-120+i%17,-90+i%73,-100+(i*13)%191);
        const auto to=q(120-i%23,-80+(i*19)%91,100-(i*7)%187);
        const auto hit=box.sweep(from,to);
        bool sampled=false;
        for(int step=0;step<=2048;++step) {
            bool occupied=true;
            for(unsigned axis=0;axis<3;++axis) {
                const double value=from[axis]+(double(to[axis])-from[axis])*step/2048.;
                occupied&=value>=box.solids[0].minimum[axis]*256 && value<=box.solids[0].maximum[axis]*256;
            }
            sampled|=occupied;
        }
        if(sampled){++sampled_hits;require(bool(hit),"sweep missed sampled interior occupancy");}
        if(hit)for(unsigned axis=0;axis<3;++axis) {
            const double value=from[axis]+(double(to[axis])-from[axis])*hit->numerator/hit->denominator;
            require(value>=box.solids[0].minimum[axis]*256-1e-7 && value<=box.solids[0].maximum[axis]*256+1e-7,
                "sweep reported a point outside the solid");
        }
    }
    require(sampled_hits>20,"dense sweep fixture missed the room");
    const auto long_hit=wall.sweep(q(-16512,-24,0),q(16512,-24,0));
    require(long_hit && long_hit->numerator*2==long_hit->denominator,"bounded long sweep overflowed");
    auto invalid=wall;invalid.solids.push_back(invalid.solids[0]);rejects([&]{invalid.validate();});
    invalid=wall;invalid.solids[0].id=0;rejects([&]{invalid.validate();});
    invalid=wall;invalid.solids[0].maximum[0]=0;rejects([&]{invalid.validate();});
    invalid=wall;invalid.solids[0].minimum[0]=-8193;rejects([&]{invalid.validate();});
    invalid.solids.resize(33);rejects([&]{invalid.validate();});
    rejects([&]{static_cast<void>(wall.sweep({std::numeric_limits<int>::min(),0,0},{0,0,0}));});
    rejects([&]{static_cast<void>(wall.sweep({}, {},q(129,0,0)));});
    rejects([&]{static_cast<void>(wall.sweep({}, {},{-1,0,0}));});
    require(!ArenaInterior{}.sweep(q(-10,0,0),q(10,0,0)),"empty interior introduced a collision");
}
}
int main()try{checks();std::cout<<"interior collision checks passed\n";return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
