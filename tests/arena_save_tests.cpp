#include "starfox/simulation/arena_save.hpp"
#include <cmath>
#include <algorithm>
#include <iostream>
#include <numbers>
#include <stdexcept>
using namespace starfox::simulation;
namespace {
void check(bool value,const char* message) {if(!value) throw std::runtime_error(message);}
template<class F> void rejects(F action) {
    bool rejected=false;try {action();} catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"invalid save accepted");
}
TrigTables fixture() {
    std::vector<std::uint8_t> bytes(0x8000);
    for(unsigned i=0;i<256;++i) {
        const auto bits=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(32767*std::sin(2*std::numbers::pi*i/256))));
        bytes[512+i*2]=static_cast<std::uint8_t>(bits);bytes[513+i*2]=static_cast<std::uint8_t>(bits>>8);
    }
    return TrigTables::load(starfox::assets::RomImage{std::move(bytes)},
        starfox::assets::SymbolMap::parse("SINTAB $008000\nCOSTAB $008100\nSINTAB16 $008200\n"));
}
void reseal(std::vector<std::uint8_t>& bytes) {
    std::uint64_t sum=14695981039346656037ULL;
    for(std::size_t i=0;i<bytes.size()-8;++i) {sum^=bytes[i];sum*=1099511628211ULL;}
    for(unsigned i=0;i<8;++i) bytes[bytes.size()-8+i]=static_cast<std::uint8_t>(sum>>(i*8));
}
}
int main() try {
    constexpr std::uint32_t manifest=0x12345678;
    const auto trig=fixture();
    // Version 9 owns the optional targeting rules, charge and live guided shots.
    for(const auto ships:{ArenaShips{},ArenaShips{ArenaShip::interceptor,ArenaShip::sentinel}}) {
        ArenaCombat locked({}, {},shield_sentry_program(),ships,true),continued;
        std::array<AllRangeControls,2> input{};
        for(auto& p:input){p.lock=true;p.brake=true;}
        for(unsigned tick=0;tick<11;++tick) {
            locked.tick(input,{tick>=9,tick>=9},trig);
            const auto bytes=encode_arena_save(locked.state(),manifest);
            check(bytes[8]==9 && bytes[12]==9,"lock-on format identity missing");
            continued.restore(std::get<ArenaCombatState>(decode_arena_save(bytes,manifest,true)));
            check(continued.state()==locked.state(),"lock-on snapshot lost state");
            if(tick==9) {
                check(std::any_of(locked.state().shots.begin(),locked.state().shots.end(),[](const auto& s){return s.life && s.lock_target;}),"save fixture lacks guided shots");
                const auto suffix=bytes.size()-8-132;
                for(const auto offset:{suffix+1,suffix+4}) {
                    auto bad=bytes;bad[offset]=255;reseal(bad);
                    rejects([&]{decode_arena_save(bad,manifest,true);});
                }
                rejects([&]{decode_arena_save(bytes,manifest,false);});
            }
        }
        for(unsigned tick=0;tick<100;++tick){locked.tick(input,{true,true},trig);continued.tick(input,{true,true},trig);}
        check(locked.state()==continued.state(),"guided save continuation diverged");
    }
    std::array<AllRangeControls,2> controls{};controls[0].brake=true;
    ArenaCombat original;
    for(unsigned tick=0;tick<30;++tick) original.tick(controls,{true,true},trig);
    const auto encoded=encode_arena_save(original.state(),manifest);
    check(encoded.size()==3600,"combat format size changed without version review");
    check(encoded[16]==0x78 && encoded[17]==0x56 && encoded[18]==0x34 && encoded[19]==0x12,"manifest endian changed");
    const auto decoded=decode_arena_save(encoded,manifest,true);
    check(std::get<ArenaCombatState>(decoded)==original.state(),"combat round trip lost fields");
    check(encode_arena_save(decoded,manifest)==encoded,"encoding not canonical");
    ArenaCombat resumed;resumed.restore(std::get<ArenaCombatState>(decoded));
    for(unsigned tick=30;tick<200;++tick) {original.tick(controls,{true,true},trig);resumed.tick(controls,{true,true},trig);}
    check(original.state()==resumed.state() && resumed.state().clear_tick,"saved combat continuation diverged");
    const auto clear=encode_arena_save(resumed.state(),manifest);
    check(std::get<ArenaCombatState>(decode_arena_save(clear,manifest,true))==resumed.state(),"clear lost state");
    // Natural death, a live respawn countdown, and its continuation retain both players.
    ArenaCombat lifecycle;std::array<AllRangeControls,2> passive{};passive[0].brake=true;passive[1].yaw=1;
    for(unsigned tick=0;tick<1000 && !lifecycle.state().respawn[0];++tick) lifecycle.tick(passive,{},trig);
    check(lifecycle.state().respawn[0]>0,"fixture never reached respawn");
    ArenaCombat rejoined;rejoined.restore(std::get<ArenaCombatState>(decode_arena_save(encode_arena_save(lifecycle.state(),manifest),manifest,true)));
    for(unsigned tick=0;tick<70;++tick) {lifecycle.tick(passive,{},trig);rejoined.tick(passive,{},trig);}
    check(lifecycle.state()==rejoined.state() && rejoined.state().health[0]>0,"saved respawn continuation diverged");
    AllRangeFlight flight;std::array<AllRangeControls,2> steering{};steering[0].yaw=-1;steering[1].pitch=-1;
    for(unsigned tick=0;tick<100;++tick) flight.tick(steering,trig);
    const auto flight_bytes=encode_arena_save(flight.state(),manifest);
    check(flight_bytes.size()==88,"flight format size changed without version review");
    check(std::get<AllRangeState>(decode_arena_save(flight_bytes,manifest,false))==flight.state(),"signed flight fields lost");
    rejects([&]{decode_arena_save(encoded,manifest+1,true);});
    rejects([&]{decode_arena_save(encoded,manifest,false);});
    rejects([&]{decode_arena_save(flight_bytes,manifest,true);});
    for(std::size_t length=0;length<encoded.size();++length)
        rejects([&]{decode_arena_save(std::span(encoded).first(length),manifest,true);});
    for(const auto offset:{0U,8U,10U,12U,16U,20U,100U,3599U}) {
        auto corrupt=encoded;corrupt[offset]^=1;rejects([&]{decode_arena_save(corrupt,manifest,true);});
    }
    auto extra=encoded;extra.push_back(0);rejects([&]{decode_arena_save(extra,manifest,true);});
    auto oversized=encoded;oversized.resize(arena_save_limit+1);rejects([&]{decode_arena_save(oversized,manifest,true);});
    auto bad_flag=flight_bytes;bad_flag[55]=2;reseal(bad_flag);
    rejects([&]{decode_arena_save(bad_flag,manifest,false);});
    auto bad_health=encoded;bad_health[80]=101;bad_health[81]=0;reseal(bad_health);
    rejects([&]{decode_arena_save(bad_health,manifest,true);});
    auto invalid=original.state();invalid.health[0]=101;rejects([&]{encode_arena_save(invalid,manifest);});
    ArenaCombat walkers,walker_resume;
    for(unsigned tick=0;tick<120;++tick) {
        std::array<AllRangeControls,2> input{};
        for(auto& p:input) {p.transform=tick==0;p.brake=tick>=15;p.pitch=tick>=15 && tick<21?-1:0;}
        walkers.tick(input,{tick>=21,tick>=21},trig);
        if(tick==17) {
            const auto bytes=encode_arena_save(walkers.state(),manifest);
            check(bytes.size()==3604 && bytes[8]==2 && bytes[12]==2,"walker save version missing");
            walker_resume.restore(std::get<ArenaCombatState>(decode_arena_save(bytes,manifest,true)));
            auto bad=bytes;bad[80]=255;reseal(bad);rejects([&]{decode_arena_save(bad,manifest,true);});
            bad=bytes;bad[81]=2;reseal(bad);rejects([&]{decode_arena_save(bad,manifest,true);});
        } else if(tick>17)walker_resume.tick(input,{tick>=21,tick>=21},trig);
    }
    check(walkers.state()==walker_resume.state(),"walker combat checkpoint diverged");
    check(walkers.state().clear_tick && walkers.state().damage_dealt[0] && walkers.state().damage_dealt[1],
        "two ground pilots did not defeat sentry");
    check(walkers.state().flight.pilots[0].vehicle==ArenaVehicle::walker && walkers.state().flight.pilots[1].vehicle==ArenaVehicle::walker,
        "walker combat reset vehicle identity");
    for(unsigned exposed=0;exposed<2;++exposed) {
        ArenaCombat life;
        std::array<AllRangeControls,2> input{};
        input[exposed].transform=true;input[exposed].brake=true;input[1-exposed].yaw=exposed?-1:1;
        life.tick(input,{},trig);input[exposed].transform=false;
        while(life.state().flight.ticks<800 && !life.state().respawn[exposed])life.tick(input,{},trig);
        check(life.state().respawn[exposed]==60 && life.state().reserves[exposed]==1,"walker did not enter natural respawn");
        check(life.state().flight.pilots[exposed].vehicle==ArenaVehicle::walker && !life.state().flight.pilots[exposed].active,
            "walker death changed mode or left a ghost actor");
        check(life.state().health[1-exposed] && life.state().flight.pilots[1-exposed].active,"walker death removed partner");
        const auto dead=life.state().flight.pilots[exposed];
        ArenaCombat resumed_life;
        resumed_life.restore(std::get<ArenaCombatState>(decode_arena_save(encode_arena_save(life.state(),manifest),manifest,true)));
        for(unsigned tick=0;tick<60;++tick) {
            life.tick(input,{},trig);resumed_life.tick(input,{},trig);
            check(life.state()==resumed_life.state(),"walker respawn checkpoint diverged");
            if(tick<59)check(life.state().flight.pilots[exposed]==dead,"dead walker moved before respawn");
        }
        check(life.state().health[exposed]==100 && life.state().reserves[exposed]==1
            && life.state().flight.pilots[exposed].vehicle==ArenaVehicle::flight && life.state().flight.pilots[exposed].active,
            "walker respawn did not return the same slot to flight");
    }

    ArenaTerrain hills;for(unsigned i=0;i<81;++i)hills.elevations[i]=static_cast<std::uint16_t>((i*37)%513);
    AllRangeFlight terrain_flight(2,{},hills),terrain_resume;
    for(unsigned tick=0;tick<200;++tick) {
        std::array<AllRangeControls,2> input{};
        input[0].transform=tick==0 || tick==120;input[1].transform=tick==4 || tick==150;
        input[0].pitch=-1;input[1].pitch=1;input[1].yaw=1;
        terrain_flight.tick(input,trig);
        if(tick==70) {
            const auto bytes=encode_arena_save(terrain_flight.state(),manifest);
            check(bytes.size()==254 && bytes[8]==3 && bytes[12]==3,"terrain codec version/size incorrect");
            const auto saved=decode_arena_save(bytes,manifest,false);
            check(std::get<AllRangeState>(saved)==terrain_flight.state(),"terrain codec lost grid or pilots");
            check(encode_arena_save(saved,manifest)==bytes,"terrain codec is not canonical");
            terrain_resume.restore(std::get<AllRangeState>(saved));
            auto bad=bytes;bad[84]=1;bad[85]=2;reseal(bad);
            rejects([&]{decode_arena_save(bad,manifest,false);});
            for(std::size_t len=80;len<bytes.size();++len)
                rejects([&]{decode_arena_save(std::span(bytes).first(len),manifest,false);});
        } else if(tick>70)terrain_resume.tick(input,trig);
    }
    check(terrain_flight.state()==terrain_resume.state(),"terrain checkpoint continuation diverged");
    ArenaTerrain plateau;plateau.elevations.fill(128);
    ArenaCombat terrain_combat(plateau),combat_resume;
    for(unsigned tick=0;tick<160;++tick) {
        std::array<AllRangeControls,2> input{};
        for(auto& p:input) {p.transform=tick==0;p.brake=tick>=15;p.pitch=tick>=15 && tick<21?-1:0;}
        terrain_combat.tick(input,{tick>=22,tick>=22},trig);
        if(tick==35) {
            const auto bytes=encode_arena_save(terrain_combat.state(),manifest);
            check(bytes.size()==3766 && bytes[8]==3,"terrain combat save format mismatch");
            const auto saved=decode_arena_save(bytes,manifest,true);
            check(std::get<ArenaCombatState>(saved)==terrain_combat.state(),"terrain combat round trip lost state");
            check(encode_arena_save(saved,manifest)==bytes,"terrain combat codec not canonical");
            combat_resume.restore(std::get<ArenaCombatState>(saved));
            auto bad=bytes;bad[84]=1;bad[85]=2;reseal(bad);rejects([&]{decode_arena_save(bad,manifest,true);});
        } else if(tick>35)combat_resume.tick(input,{tick>=22,tick>=22},trig);
    }
    check(terrain_combat.state()==combat_resume.state() && terrain_combat.state().clear_tick
        && terrain_combat.state().damage_dealt[0] && terrain_combat.state().damage_dealt[1],
        "terrain combat checkpoint failed to retain two-player clear");

    ArenaInterior room{{{8,{-512,-512,200},{512,0,216}}}};
    AllRangeFlight interior(2,{}, {},room),interior_resume;
    auto start=interior.state();start.pilots[1].yaw=32768;interior.restore(start);
    for(unsigned tick=0;tick<150;++tick) {
        std::array<AllRangeControls,2> input{};
        for(auto& pilot:input){pilot.transform=tick==0;pilot.pitch=-1;}
        interior.tick(input,trig);
        if(tick==60) {
            const auto bytes=encode_arena_save(interior.state(),manifest);
            check(bytes[8]==4 && bytes[12]==4 && bytes.size()==269,"interior flight codec version/size wrong");
            const auto restored=decode_arena_save(bytes,manifest,false);
            check(std::get<AllRangeState>(restored)==interior.state() && encode_arena_save(restored,manifest)==bytes,
                "interior save lost layout or canonical encoding");
            interior_resume.restore(std::get<AllRangeState>(restored));
            for(unsigned count:{0U,33U}) {auto bad=bytes;bad[246]=static_cast<std::uint8_t>(count);reseal(bad);
                rejects([&]{decode_arena_save(bad,manifest,false);});}
            auto bad=bytes;bad[247]=bad[248]=0;reseal(bad);rejects([&]{decode_arena_save(bad,manifest,false);});
            bad=bytes;bad[249]=1;bad[250]=32;reseal(bad);rejects([&]{decode_arena_save(bad,manifest,false);});
            bad=bytes;const auto embedded_z=201*256;
            for(unsigned i=0;i<4;++i)bad[40+i]=static_cast<std::uint8_t>(embedded_z>>(i*8));
            reseal(bad);rejects([&]{decode_arena_save(bad,manifest,false);});
            for(std::size_t size=246;size<bytes.size();++size)
                rejects([&]{decode_arena_save(std::span(bytes).first(size),manifest,false);});
        } else if(tick>60)interior_resume.tick(input,trig);
    }
    check(interior.state()==interior_resume.state() && interior.state().pilots[0].position[2]==176*256
        && interior.state().pilots[1].position[2]<-500*256,"interior checkpoint changed independent wall movement");
    auto maximum=AllRangeFlight(2,{},plateau).state();
    for(unsigned id=32;id>0;--id)maximum.interior.solids.push_back({id,{1000+int(id)*4,-512,1000},{1001+int(id)*4,0,1001}});
    const auto maximum_bytes=encode_arena_save(maximum,manifest);
    check(maximum_bytes.size()==703,"maximum interior flight save size changed");
    auto canonical=std::get<AllRangeState>(decode_arena_save(maximum_bytes,manifest,false));
    std::reverse(maximum.interior.solids.begin(),maximum.interior.solids.end());
    check(canonical==maximum && encode_arena_save(maximum,manifest)==maximum_bytes,"solid reorder changed canonical save data");
    auto duplicate=maximum_bytes;duplicate[261]=duplicate[247];duplicate[262]=duplicate[248];reseal(duplicate);
    rejects([&]{decode_arena_save(duplicate,manifest,false);});
    ArenaCombat interior_combat({},room),interior_combat_resume;
    for(unsigned tick=0;tick<200;++tick) {
        interior_combat.tick(controls,{true,true},trig);
        if(tick==30) {
            const auto bytes=encode_arena_save(interior_combat.state(),manifest);
            check(bytes.size()==3781 && bytes[8]==4,"interior combat codec version/size wrong");
            const auto saved=decode_arena_save(bytes,manifest,true);
            check(std::get<ArenaCombatState>(saved)==interior_combat.state()
                && encode_arena_save(saved,manifest)==bytes,"interior combat codec lost canonical state");
            interior_combat_resume.restore(std::get<ArenaCombatState>(saved));
        } else if(tick>30)interior_combat_resume.tick(controls,{true,true},trig);
    }
    check(interior_combat.state()==interior_combat_resume.state() && interior_combat.state().clear_tick
        && interior_combat.state().damage_dealt[0] && interior_combat.state().damage_dealt[1],
        "interior combat checkpoint changed two-player clear");
    auto maximum_combat=ArenaCombat(plateau).state();maximum_combat.flight.interior=maximum.interior;
    const auto full=encode_arena_save(maximum_combat,manifest);
    check(full.size()==4215 && std::get<ArenaCombatState>(decode_arena_save(full,manifest,true))==maximum_combat,
        "maximum interior combat checkpoint exceeds shared reader bound");

    ArenaCombat programmed({}, {},pulse_sentry_program()),program_resume;
    bool windup_saved=false,recovery_saved=false;
    for(unsigned tick=0;tick<240;++tick) {
        std::array<AllRangeControls,2> input{};
        for(unsigned p=0;p<2;++p){input[p].transform=tick==0;input[p].brake=tick>=15;input[p].pitch=tick>=15 && tick<23+p?-1:0;}
        programmed.tick(input,{tick>=26,tick>=26},trig);
        const auto bytes=encode_arena_save(programmed.state(),manifest);
        check(bytes[8]==5 && bytes.size()==3825,"program save version/size changed");
        const auto decoded=decode_arena_save(bytes,manifest,true);
        check(std::get<ArenaCombatState>(decoded)==programmed.state() && encode_arena_save(decoded,manifest)==bytes,"program save lost canonical state");
        windup_saved|=programmed.state().boss_runtime.stage==ArenaBossStage::windup;
        recovery_saved|=programmed.state().boss_runtime.stage==ArenaBossStage::recovery;
        if(tick==20) {
            program_resume.restore(std::get<ArenaCombatState>(decoded));
            for(std::size_t length=0;length<bytes.size();++length)rejects([&]{decode_arena_save(std::span(bytes).first(length),manifest,true);});
            for(const auto offset:{3759U,3763U,3773U,3802U,3803U,3804U}) {
                auto bad=bytes;bad[offset]=255;reseal(bad);rejects([&]{decode_arena_save(bad,manifest,true);});
            }
            rejects([&]{decode_arena_save(bytes,manifest,false);});
        } else if(tick>20)program_resume.tick(input,{tick>=26,tick>=26},trig);
    }
    check(windup_saved && recovery_saved && programmed.state().clear_tick && programmed.state()==program_resume.state(),
        "programmed boss checkpoint continuation diverged");
    ArenaCombat patrol({}, {},patrol_sentry_program()),patrol_resume;
    for(unsigned tick=0;tick<360;++tick) {
        std::array<AllRangeControls,2> input{};
        for(unsigned p=0;p<2;++p){input[p].transform=tick==0;input[p].brake=tick>=15;input[p].pitch=tick>=15 && tick<23+p?-1:0;}
        patrol.tick(input,{tick>=26,tick>=26},trig);
        const auto bytes=encode_arena_save(patrol.state(),manifest);
        const auto decoded=decode_arena_save(bytes,manifest,true);
        check(bytes[8]==6 && bytes.size()==3829 && std::get<ArenaCombatState>(decoded)==patrol.state()
            && encode_arena_save(decoded,manifest)==bytes,"patrol save lost canonical state");
        if(tick==29) {
            patrol_resume.restore(std::get<ArenaCombatState>(decoded));
            for(const auto offset:{3802U,3804U}) {
                auto bad=bytes;bad[offset]=0;bad[offset+1]=0;reseal(bad);
                rejects([&]{decode_arena_save(bad,manifest,true);});
            }
        } else if(tick>29)patrol_resume.tick(input,{tick>=26,tick>=26},trig);
    }
    check(patrol.state()==patrol_resume.state() && patrol.state().clear_tick
        && patrol.state().damage_dealt[0] && patrol.state().damage_dealt[1],"patrol checkpoint changed co-op completion");

    ArenaCombat shield({}, {},shield_sentry_program()),shield_resume;
    for(unsigned tick=0;tick<400;++tick) {
        std::array<AllRangeControls,2> input{};
        for(unsigned p=0;p<2;++p){input[p].transform=tick==0;input[p].brake=tick>=15;input[p].pitch=tick>=15 && tick<23+p?-1:0;}
        shield.tick(input,{tick>=26,tick>=26},trig);
        const auto bytes=encode_arena_save(shield.state(),manifest);
        const auto decoded=decode_arena_save(bytes,manifest,true);
        check(bytes[8]==7 && std::get<ArenaCombatState>(decoded)==shield.state()
            && encode_arena_save(decoded,manifest)==bytes,"weak point save lost canonical state");
        if(tick==45) {
            shield_resume.restore(std::get<ArenaCombatState>(decoded));
            for(const auto offset:{3806U,3811U,3819U}) {
                auto bad=bytes;bad[offset]=255;reseal(bad);rejects([&]{decode_arena_save(bad,manifest,true);});
            }
            for(std::size_t length=0;length<bytes.size();++length)rejects([&]{decode_arena_save(std::span(bytes).first(length),manifest,true);});
        }
        else if(tick>45)shield_resume.tick(input,{tick>=26,tick>=26},trig);
    }
    check(shield.state()==shield_resume.state() && shield.state().clear_tick,"weak point continuation diverged");
    auto mixed=shield_sentry_program();mixed.patrol=ArenaBossPatrol{96,120};
    ArenaCombat moving_shield({}, {},mixed);
    check(std::get<ArenaCombatState>(decode_arena_save(encode_arena_save(moving_shield.state(),manifest),manifest,true))==moving_shield.state(),"moving parts definition lost in save");

    ArenaCombat program_lifecycle({}, {},pulse_sentry_program());
    for(unsigned tick=0;tick<2000 && !program_lifecycle.state().respawn[0] && !program_lifecycle.state().respawn[1];++tick) {
        std::array<AllRangeControls,2> input{};for(auto& p:input){p.transform=tick==0;p.brake=tick>=15;}
        program_lifecycle.tick(input,{},trig);
    }
    check(program_lifecycle.state().respawn[0] || program_lifecycle.state().respawn[1],"program fixture missed natural death");
    ArenaCombat lifecycle_resume;lifecycle_resume.restore(std::get<ArenaCombatState>(decode_arena_save(encode_arena_save(program_lifecycle.state(),manifest),manifest,true)));
    for(unsigned tick=0;tick<70;++tick){program_lifecycle.tick({}, {},trig);lifecycle_resume.tick({}, {},trig);}
    check(program_lifecycle.state()==lifecycle_resume.state(),"programmed respawn continuation changed target or timing");
    auto largest=pulse_sentry_program();largest.phases.clear();
    for(unsigned i=0;i<8;++i)largest.phases.push_back({static_cast<std::uint16_t>(i+1),static_cast<std::uint16_t>(4096-i*100),120,120,128,512,5,true});
    ArenaCombat maximum_program(plateau,maximum.interior,largest);
    const auto program_bytes=encode_arena_save(maximum_program.state(),manifest);
    check(program_bytes.size()==4343 && std::get<ArenaCombatState>(decode_arena_save(program_bytes,manifest,true))==maximum_program.state(),"maximum program/interior save failed");


    const ArenaShips classes{ArenaShip::interceptor,ArenaShip::sentinel};
    AllRangeFlight varied_flight{2,{}, {},{},classes};
    auto class_flight_bytes=encode_arena_save(varied_flight.state(),manifest);
    check(class_flight_bytes[8]==8 && std::get<AllRangeState>(decode_arena_save(class_flight_bytes,manifest,false))==varied_flight.state(),"ship flight save failed");
    for(unsigned offset:{24U,25U,26U}){auto bad=class_flight_bytes;bad[offset]=255;reseal(bad);rejects([&]{decode_arena_save(bad,manifest,false);});}
    for(unsigned layout=0;layout<4;++layout) {
        ArenaCombat varied({}, {},layout==0?std::nullopt:std::optional{layout==1?pulse_sentry_program():layout==2?patrol_sentry_program():shield_sentry_program()},classes);
        auto dead=varied.state();dead.health[0]=0;dead.flight.pilots[0].active=false;dead.damage_received[0]=100;dead.reserves[0]=1;dead.respawn[0]=1;varied.restore(dead);
        const auto bytes=encode_arena_save(varied.state(),manifest);
        check(bytes[8]==8,"ship combat did not use version 8");
        ArenaCombat continued;continued.restore(std::get<ArenaCombatState>(decode_arena_save(bytes,manifest,true)));
        for(unsigned tick=0;tick<40;++tick){varied.tick({}, {},trig);continued.tick({}, {},trig);}
        check(varied.state()==continued.state(),"ship combat continuation diverged");
        check(varied.state().flight.pilots[0].ship==classes[0] && varied.state().flight.pilots[1].ship==classes[1],"respawn changed ship class");
        check(varied.state().health[0]>0,"ship fixture did not respawn");
    }
    std::cout<<"arena save checks passed: bounded codec, identity, corruption, signed fields, combat/respawn continuation\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
