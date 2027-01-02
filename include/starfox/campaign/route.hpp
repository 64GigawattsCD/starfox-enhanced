#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "starfox/simulation/arena_interior.hpp"
#include "starfox/simulation/arena_terrain.hpp"
#include "starfox/simulation/arena_boss.hpp"
#include "starfox/simulation/flight_gates.hpp"
#include "starfox/simulation/arena_ground_controller.hpp"
namespace starfox::campaign {
inline constexpr std::uint32_t ending=std::numeric_limits<std::uint32_t>::max();
struct Exit {std::string name;std::uint32_t target{ending};};
enum class MissionKind : std::uint8_t {native,arena_sentry};
struct FlightGates {
    std::uint32_t origin_cursor{};
    std::uint16_t origin_wait{},maximum_step{};
    std::vector<simulation::FlightGate> gates;
    std::uint8_t completion_exit{}; // Zero preserves native routing; otherwise selects a declared exit.
    simulation::AuthoredFlightGates create() const {return {origin_cursor,origin_wait,gates,maximum_step};}
};
struct Mission {std::string id,start_symbol;std::vector<Exit> exits;MissionKind kind{MissionKind::native};std::array<std::uint16_t,81> terrain{};simulation::ArenaInterior interior{};std::optional<simulation::ArenaBossProgram> boss_program;bool lock_on{};std::optional<FlightGates> flight_gates;std::vector<simulation::DockSite> mechs;std::optional<std::array<simulation::DockPoint,2>> ground_entry;
    std::array<simulation::DockPoint,2> ground_spawn() const {
        if(ground_entry)return *ground_entry;
        const simulation::ArenaTerrain ground{terrain};std::array<simulation::DockPoint,2> result{};
        for(unsigned p=0;p<2;++p)result[p]={p?48*256:-48*256,ground.surface_y(p?48*256:-48*256,-1400*256)-256*256,-1400*256};
        return result;
    }
};
struct Route {
    std::uint32_t identity{},entry{};
    std::vector<Mission> missions;
    bool authored_boss_meter{};
    bool authored_component_meter{};
    [[nodiscard]] bool has_flight_gates() const noexcept {
        return std::any_of(missions.begin(),missions.end(),[](const auto& m){return m.flight_gates.has_value();});
    }
    [[nodiscard]] bool has_arena() const noexcept {
        return std::any_of(missions.begin(),missions.end(),[](const auto& mission) {return mission.kind==MissionKind::arena_sentry;});
    }
    [[nodiscard]] bool has_terrain() const noexcept {
        return std::any_of(missions.begin(),missions.end(),[](const auto& m) {
            return std::any_of(m.terrain.begin(),m.terrain.end(),[](auto h){return h!=0;});
        });
    }
    [[nodiscard]] bool has_interior() const noexcept {
        return std::any_of(missions.begin(),missions.end(),[](const auto& m){return !m.interior.solids.empty();});
    }
    [[nodiscard]] bool has_boss_program() const noexcept {
        return std::any_of(missions.begin(),missions.end(),[](const auto& m){return m.boss_program.has_value();});
    }
    [[nodiscard]] bool has_lock_on() const noexcept {
        return std::any_of(missions.begin(),missions.end(),[](const auto& m){return m.lock_on;});
    }
    static bool valid_id(const std::string& id) {
        return !id.empty() && id.size()<=64 && id[0]>='a' && id[0]<='z'
            && std::all_of(id.begin(),id.end(),[](char c) {return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-';});
    }
    static bool valid_exit(const std::string& name) {
        if(name=="clear") return true;
        for(unsigned value=1;value<=16;++value)
            if(value!=8 && value!=9 && value!=10 && name=="native-"+std::to_string(value)) return true;
        return false;
    }
    void validate() const {
        const auto fail=[] {throw std::runtime_error("Invalid authored campaign route");};
        if(authored_component_meter && !authored_boss_meter) fail();
        if(missions.empty() || missions.size()>256 || entry>=missions.size()) fail();
        std::vector<bool> reached(missions.size()),finishes(missions.size());
        for(std::size_t i=0;i<missions.size();++i) {
            const auto& m=missions[i];
            if(m.flight_gates) {
                if(m.kind!=MissionKind::native)fail();
                if(m.flight_gates->completion_exit) {
                    const auto name="native-"+std::to_string(m.flight_gates->completion_exit);
                    if(!valid_exit(name) || std::none_of(m.exits.begin(),m.exits.end(),[&](const auto& e){return e.name==name;}))fail();
                }
                try {static_cast<void>(m.flight_gates->create());}catch(const std::invalid_argument&){fail();}
            }
            if(m.ground_entry && m.mechs.empty())fail();
            const bool tanks=std::any_of(m.mechs.begin(),m.mechs.end(),[](const auto& site){return site.body.kind==simulation::DockBodyKind::tank;});
            if(tanks && !m.ground_entry)fail();
            if(m.ground_entry)for(const auto& point:*m.ground_entry)
                if(point[1]<-2048*256 || point[1]>-24*256 || point[0]<-4072*256 || point[0]>4072*256 || point[2]<-4072*256 || point[2]>4072*256)fail();
            if(m.ground_entry) {
                const auto& entry=*m.ground_entry;
                if(std::abs(entry[0][0]-entry[1][0])<48*256 && std::abs(entry[0][1]-entry[1][1])<48*256 && std::abs(entry[0][2]-entry[1][2])<48*256)fail();
                simulation::ArenaInterior cores;
                for(unsigned p=0;p<2;++p){simulation::ArenaSolid box;box.id=p+1;
                    for(unsigned a=0;a<3;++a){if(entry[p][a]%256)fail();box.minimum[a]=entry[p][a]/256-24;box.maximum[a]=entry[p][a]/256+24;}
                    cores.solids.push_back(box);
                }
                const simulation::ArenaTerrain terrain{m.terrain};
                if(m.boss_program)try{m.boss_program->validate();}catch(const std::invalid_argument&){fail();}
                const unsigned period=m.boss_program && m.boss_program->patrol?m.boss_program->patrol->period:1;
                auto from=simulation::arena_boss_position(terrain,m.boss_program,0);
                for(unsigned tick=0;tick<=period;++tick){const auto to=simulation::arena_boss_position(terrain,m.boss_program,tick);
                    if(cores.sweep(from,to,{120*256,120*256,120*256}))fail();
                    if(m.boss_program)for(const auto& part:m.boss_program->weak_points){const int radius=part.radius*256;
                        if(cores.sweep(simulation::arena_weak_point_position(from,part),simulation::arena_weak_point_position(to,part),{radius,radius,radius}))fail();}
                    from=to;
                }
            }
            if(!m.mechs.empty()) {
                if(m.kind!=MissionKind::arena_sentry)fail();
                const simulation::ArenaTerrain terrain{m.terrain};
                const auto spawn=m.ground_spawn();
                try {
                    simulation::ArenaGroundController checked{simulation::DockableWorld(m.mechs,m.interior,spawn),terrain};
                    for(const auto& site:m.mechs) {
                        simulation::ArenaSolid hull;hull.id=1;
                        for(unsigned a=0;a<3;++a){hull.minimum[a]=site.position[a]-site.half_extent[a];hull.maximum[a]=site.position[a]+site.half_extent[a];}
                        simulation::validate_arena_boss_layout(simulation::ArenaInterior{{hull}},terrain,m.boss_program);
                    }
                }
                catch(const std::invalid_argument&){fail();}
            }
            if(m.lock_on && m.kind!=MissionKind::arena_sentry)fail();
            if(m.boss_program) {
                if(m.kind!=MissionKind::arena_sentry)fail();
                try {m.boss_program->validate();}catch(const std::invalid_argument&){fail();}
            }
            if(std::any_of(m.terrain.begin(),m.terrain.end(),[&](auto h){return h>512 || (h && m.kind!=MissionKind::arena_sentry);})) fail();
            if(!m.interior.solids.empty()) {
                if(m.kind!=MissionKind::arena_sentry)fail();
                try {simulation::validate_arena_boss_layout(m.interior,simulation::ArenaTerrain{m.terrain},m.boss_program);}
                catch(const std::invalid_argument&) {fail();}
            }
            if(!valid_id(m.id) || m.start_symbol.size()>128
                || m.exits.empty() || m.exits.size()>16) fail();
            const auto letter=[](char c) {return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';};
            if(m.kind==MissionKind::native) {
                if(m.start_symbol.empty() || !letter(m.start_symbol[0]) || !std::all_of(m.start_symbol.begin(),m.start_symbol.end(),[&](char c) {
                    return letter(c)||(c>='0'&&c<='9');})) fail();
            } else if(m.kind==MissionKind::arena_sentry) {
                if(!m.start_symbol.empty() || m.exits.size()!=1 || m.exits[0].name!="clear") fail();
            } else fail();
            for(std::size_t j=0;j<i;++j) if(missions[j].id==m.id) fail();
            bool clear=false;
            for(std::size_t j=0;j<m.exits.size();++j) {
                const auto& e=m.exits[j];
                if(!valid_exit(e.name) || (e.target!=ending && e.target>=missions.size())) fail();
                for(std::size_t k=0;k<j;++k) if(m.exits[k].name==e.name) fail();
                clear|=e.name=="clear";finishes[i]=finishes[i] || e.target==ending;
            }
            if(!clear) fail();
        }
        reached[entry]=true;
        for(std::size_t pass=0;pass<missions.size();++pass)
            for(std::size_t i=0;i<missions.size();++i)
                for(const auto& e:missions[i].exits) if(e.target!=ending) {
                    if(reached[i]) reached[e.target]=true;
                    if(finishes[e.target]) finishes[i]=true;
                }
        if(std::find(reached.begin(),reached.end(),false)!=reached.end()
            || std::find(finishes.begin(),finishes.end(),false)!=finishes.end()) fail();
    }
    std::uint32_t next(std::uint32_t current,unsigned native_exit,bool gates_complete=false) const {
        if(current>=missions.size()) throw std::runtime_error("Invalid campaign position");
        const auto& gates=missions[current].flight_gates;
        if(gates_complete && gates && gates->completion_exit) native_exit=gates->completion_exit;
        const auto specific="native-"+std::to_string(native_exit);
        const auto& exits=missions[current].exits;
        for(const auto& e:exits) if(e.name==specific) return e.target;
        for(const auto& e:exits) if(e.name=="clear") return e.target;
        throw std::runtime_error("Campaign mission has no clear outcome");
    }
};
} // namespace starfox::campaign
