#include "starfox/input/buttons.hpp"
#include "starfox/simulation/flight_gates.hpp"
#include "starfox/input/coop_replay.hpp"
#include "starfox/campaign/pack.hpp"
#include "starfox/assets/runtime_bundle.hpp"
#include "starfox/simulation/game_simulation.hpp"
#include "starfox/timing/fixed_step.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <sstream>

// Headless observation of the real EX strategies. Reads the user's existing
// companion in memory; creates no ROM, audio device, window or save file.
int main(int argc, char** argv) try {
    if (argc < 2) {
        std::cerr << "usage: starfox_ex_coop_check ASSETS.BIN [map] [ticks] [fps] [--record PATH | --replay PATH] [--campaign PACK] [--require-clear] [--pause-check] [--stalls] [--trace-map] [--trace-flight] [--check-flight-gates-at TICK] [--observe-path-boss SHAPE | --observe-boss-components LEFT_SHAPE,RIGHT_SHAPE] [--component-groups 1..32] [--bomb-pickup-player 1|2 | --upgrade-pickup laser|wireframe --pickup-player 1|2] [--pickup-after-wireframe] [--check-pickup-identity] [--check-wireframe-shields] [--wireframe-repeat] [--laser-progression] [--laser-wing-repair-at TICK] [--pickup-outcome collect|capped|miss|absent] [--bomb-alternate-ship] [--p2-knockout-at TICK ...] [--p2-removed] [--input-at TICK:PLAYER:MASK]\n";
        return 2;
    }
    std::ifstream file(argv[1], std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open the local asset companion");
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    if (bytes.size() < 12) throw std::runtime_error("Truncated asset companion");
    const auto manifest = std::uint32_t(bytes[8]) | (std::uint32_t(bytes[9]) << 8)
        | (std::uint32_t(bytes[10]) << 16) | (std::uint32_t(bytes[11]) << 24);
    auto bundle = starfox::assets::decode_runtime_bundle(bytes, manifest);
    const std::string map = argc > 2 ? argv[2] : "LEVEL1_1";
    const auto max_ticks = argc > 3 ? std::stoul(argv[3]) : 6000UL;
    const auto fps = argc > 4 ? std::stoul(argv[4]) : 60UL;
    std::string record_path, replay_path, campaign_path, observed_boss_shape, observed_component_shapes;
    unsigned expected_component_groups=1;
    unsigned bomb_pickup_player{};
    std::string upgrade_pickup;
    bool pickup_after_wireframe{},wireframe_phase_done{};
    bool check_pickup_identity{};
    bool laser_progression{};
    bool check_wireframe_shields{};unsigned wireframe_shield_checks{};
    bool wireframe_repeat{};unsigned wireframe_collections{};
    unsigned laser_collections{},laser_fire_checks{};
    std::optional<unsigned long> laser_wing_fault_tick;
    bool wing_fault_injected{},wing_broken_seen{},wing_upgrade_lost{},wing_repair_started{},wing_repaired{};
    bool laser_initial_fire_checked{};
    std::string bomb_outcome="collect";
    bool bomb_alternate_ship{};
    std::vector<unsigned long> bomb_p2_knockout_ticks;
    bool bomb_p2_expect_removed{},bomb_p2_removed{},bomb_p2_slot_reused{};
    unsigned bomb_p2_knockouts{},bomb_p2_deaths{},bomb_p2_revivals{},bomb_p2_lives_before{};
    bool bomb_p2_dead_seen{},bomb_p2_revived{};
    const auto make_gate_probe=[] {
        std::vector<starfox::simulation::FlightGate> gates;
        for(unsigned n=1;n<=7;++n)gates.push_back({500*n,0,0,1024,1024});
        return starfox::simulation::RailFlightGates{std::move(gates),512};
    };
    unsigned gate_checkpoint_roundtrips{};
    std::optional<unsigned long> gate_origin_tick;
    std::optional<starfox::simulation::RailFlightGates> gate_probe;
    bool trace_flight = false;
    bool require_clear = false, pause_check = false, schedule_stalls = false, trace_map = false;
    std::uint32_t previous_map_cursor{};
    struct TimedInput {unsigned long tick;unsigned player,buttons;};
    std::vector<TimedInput> timed_inputs;
    for (int index = 5; index < argc; ++index) {
        const std::string option = argv[index];
        if(option=="--check-flight-gates-at" && index+1<argc) {
            const std::string value=argv[++index];
            if(value.empty() || value.find_first_not_of("0123456789")!=std::string::npos || gate_origin_tick)
                throw std::runtime_error("Expected one positive source tick for gate origin");
            gate_origin_tick=std::stoul(value);
            if(!*gate_origin_tick || *gate_origin_tick>=max_ticks)throw std::runtime_error("Gate origin outside run");
            gate_probe=make_gate_probe();
        }
        else if (option == "--trace-flight") trace_flight = true;
        else if (option == "--require-clear") require_clear = true;
        else if(option=="--laser-wing-repair-at" && index+1<argc) {
            const std::string value=argv[++index];
            if(laser_wing_fault_tick || value.empty() || value.find_first_not_of("0123456789")!=std::string::npos)
                throw std::runtime_error("Use one unsigned wing-damage tick");
            laser_wing_fault_tick=std::stoul(value);
            if(*laser_wing_fault_tick>=max_ticks) throw std::runtime_error("Wing-damage tick exceeds run limit");
        }
        else if(option=="--wireframe-repeat") wireframe_repeat=true;
        else if(option=="--check-wireframe-shields") check_wireframe_shields=true;
        else if(option=="--laser-progression") laser_progression=true;
        else if(option=="--check-pickup-identity") check_pickup_identity=true;
        else if(option=="--pickup-after-wireframe") pickup_after_wireframe=true;
        else if(option=="--upgrade-pickup" && index+1<argc) {
            upgrade_pickup=argv[++index];
            if(upgrade_pickup!="laser" && upgrade_pickup!="wireframe")
                throw std::runtime_error("Upgrade pickup must be laser or wireframe");
        }
        else if(option=="--bomb-alternate-ship") bomb_alternate_ship=true;
        else if((option=="--bomb-p2-removed" || option=="--p2-removed")) bomb_p2_expect_removed=true;
        else if((option=="--bomb-p2-knockout-at" || option=="--p2-knockout-at") && index+1<argc) {
            const std::string value=argv[++index];
            if(value.empty() || value.find_first_not_of("0123456789")!=std::string::npos)
                throw std::runtime_error("P2 knockout tick must be an unsigned integer");
            const auto tick=std::stoul(value);
            bomb_p2_knockout_ticks.push_back(tick);
            if(tick>=max_ticks) throw std::runtime_error("P2 knockout tick exceeds run limit");
        }
        else if((option=="--bomb-outcome" || option=="--pickup-outcome") && index+1<argc) {
            bomb_outcome=argv[++index];
            if(bomb_outcome!="collect" && bomb_outcome!="capped" && bomb_outcome!="miss" && bomb_outcome!="absent")
                throw std::runtime_error("Bomb outcome must be collect, capped, miss or absent");
        }
        else if((option=="--bomb-pickup-player" || option=="--pickup-player") && index+1<argc) {
            const std::string player=argv[++index];
            if(player!="1" && player!="2") throw std::runtime_error("Bomb pickup player must be 1 or 2");
            bomb_pickup_player=player=="1"?1:2;
        }
        else if (option == "--pause-check") pause_check = true;
        else if (option == "--stalls") schedule_stalls = true;
        else if (option == "--trace-map") trace_map = true;
        else if(option=="--observe-path-boss" && index+1<argc) observed_boss_shape=argv[++index];
        else if(option=="--observe-boss-components" && index+1<argc) observed_component_shapes=argv[++index];
        else if(option=="--component-groups" && index+1<argc) {
            const std::string value=argv[++index];
            if(value.empty() || value.find_first_not_of("0123456789")!=std::string::npos)
                throw std::runtime_error("Invalid component group count");
            const auto count=std::stoul(value);
            if(count<1 || count>32)
                throw std::runtime_error("Component group count must be 1 through 32");
            expected_component_groups=static_cast<unsigned>(count);
        }
        else if(option=="--input-at" && index+1<argc) {
            TimedInput press{};char first{},second{};std::istringstream spec{argv[++index]};
            if(!(spec>>press.tick>>first>>press.player>>second>>press.buttons) || !spec.eof()
                || first!=':' || second!=':' || press.tick>=max_ticks || press.player<1 || press.player>2 || press.buttons>65535)
                throw std::runtime_error("Expected --input-at zero-based-tick:player-1-or-2:decimal-button-mask");
            timed_inputs.push_back(press);
        }
        else if ((option == "--record" || option == "--replay" || option == "--campaign") && index + 1 < argc) {
            if(option == "--campaign") campaign_path = argv[++index];
            else (option == "--record" ? record_path : replay_path) = argv[++index];
        } else throw std::runtime_error("Unknown or incomplete replay option: " + option);
    }
    std::optional<starfox::campaign::Pack> campaign_pack;
    if(laser_wing_fault_tick && (upgrade_pickup!="laser" || !bomb_pickup_player || pickup_after_wireframe))
        throw std::runtime_error("Wing-repair check requires a laser collector without wireframe setup");
    if(wireframe_repeat && (upgrade_pickup!="wireframe" || !bomb_pickup_player))
        throw std::runtime_error("Repeated wireframe check requires a wireframe collector");
    if(check_wireframe_shields && (upgrade_pickup!="wireframe" || !bomb_pickup_player))
        throw std::runtime_error("Shield check requires a wireframe collector");
    if(laser_progression && (upgrade_pickup!="laser" || !bomb_pickup_player))
        throw std::runtime_error("Laser progression requires a laser pickup and collector");
    if(pickup_after_wireframe && (bomb_pickup_player!=2 || upgrade_pickup=="wireframe"
        || bomb_outcome!="collect" || bomb_alternate_ship || !bomb_p2_knockout_ticks.empty() || bomb_p2_expect_removed))
        throw std::runtime_error("Wireframe sequence requires P2 bomb/laser collection without bomb-specific setup");
    if(!upgrade_pickup.empty() && (!bomb_pickup_player || (bomb_outcome!="collect" && bomb_outcome!="miss")
        || bomb_alternate_ship))
        throw std::runtime_error("Upgrade observation requires a pickup player, collect/miss outcome and the normal ship");
    if(!upgrade_pickup.empty() && !bomb_p2_knockout_ticks.empty()
        && (bomb_outcome!="collect" || laser_progression || laser_wing_fault_tick || wireframe_repeat || check_wireframe_shields))
        throw std::runtime_error("Upgrade lifecycle checks require single collection without progression or shield branches");
    if(bomb_outcome=="miss" && (laser_progression || laser_wing_fault_tick || wireframe_repeat || check_wireframe_shields))
        throw std::runtime_error("Miss checks require a single pickup without collection-only setup");
    if(bomb_outcome!="collect" && !bomb_pickup_player)
        throw std::runtime_error("Bomb outcome requires a pickup player");
    if(bomb_alternate_ship && !bomb_pickup_player)
        throw std::runtime_error("Alternate-ship pickup check requires a pickup player");
    if(!bomb_p2_knockout_ticks.empty() && bomb_pickup_player!=1)
        throw std::runtime_error("P2 knockout pickup check requires P1 as collector");
    if(bomb_p2_knockout_ticks.size()>16 || !std::is_sorted(bomb_p2_knockout_ticks.begin(),bomb_p2_knockout_ticks.end())
        || std::adjacent_find(bomb_p2_knockout_ticks.begin(),bomb_p2_knockout_ticks.end())!=bomb_p2_knockout_ticks.end())
        throw std::runtime_error("Use up to 16 distinct ascending P2 knockout ticks");
    if(bomb_p2_expect_removed && bomb_p2_knockout_ticks.empty())
        throw std::runtime_error("Removed-P2 check requires a knockout schedule");
    if(expected_component_groups!=1 && observed_component_shapes.empty())
        throw std::runtime_error("Component group count requires component observation");
    if(!campaign_path.empty()) {
        campaign_pack=starfox::campaign::load(std::filesystem::u8path(campaign_path));
        const auto& pack=*campaign_pack;
        if(!pack.ex || !pack.supports_players(2) || pack.start_symbol!=map)
            throw std::runtime_error("Co-op probe campaign must support two players, use EX and the selected map");
        starfox::campaign::apply(pack,bundle.starfox_ex_rom,manifest);
        std::cerr<<"campaign id="<<pack.id<<" patches="<<pack.patches.size()<<'\n';
    }
    const starfox::assets::RomImage rom{std::move(bundle.starfox_ex_rom)};
    const auto symbols = starfox::assets::SymbolMap::parse(bundle.starfox_ex_symbols);
    const auto address = [&](const char* name) {
        const auto& matches = symbols.find(name);
        if (matches.empty()) throw std::runtime_error(std::string("Missing symbol: ") + name);
        return matches.front();
    };
    if(check_pickup_identity) {
        if(!campaign_pack) throw std::runtime_error("Identity lookup checks require a compiled campaign");
        // Execute the emitted native bytes themselves, stopping before the
        // original distance/reward code. Synthetic WRAM isolates pointer and
        // strategy identity, register widths and stack balance from gameplay.
        const std::array<std::array<std::uint32_t,2>,4> sites{{
            {0x13be5c,0x13c07a},{0x13cc92,0x13ced9},
            {0x13c102,0x13c2c1},{0x13c26c,0x13c2aa}}};
        unsigned checks{};
        for(const auto& site:sites) for(unsigned scenario=0;scenario<9;++scenario) {
            starfox::simulation::Wdc65816 cpu{rom};
            constexpr std::uint32_t bank=0x7e0000;
            const auto head=scenario==0?0:0x3000;
            const auto target=scenario==1?0:scenario==2?0x3300:
                scenario==6?0x3000:scenario==7?0x3200:0x3100;
            cpu.write16(bank+address("ALLST"),static_cast<std::uint16_t>(head));
            cpu.write16(bank+address("PLAYPTTWO"),static_cast<std::uint16_t>(target));
            for(unsigned n=0;n<3;++n) {
                const auto node=0x3000+n*0x100;
                cpu.write16(bank+node,n==2?0:static_cast<std::uint16_t>(node+0x100));
                // Deliberately not one of the old normal/alternate shapes.
                cpu.write16(bank+node+4,scenario==8?0x1234:0x9f08);
                auto strategy=address("TWOPLAYER_STRAT");
                if(scenario==3) strategy=address("ITEM5_STRAT"); // reused object slot
                if(scenario==4) strategy^=0x010000; // same low word, different bank
                if(scenario==5) strategy^=1; // same bank, different strategy
                cpu.write16(bank+node+22,static_cast<std::uint16_t>(strategy));
                cpu.write8(bank+node+24,static_cast<std::uint8_t>(strategy>>16));
            }
            starfox::simulation::Wdc65816Registers registers;
            registers.x=0x3400;registers.y=0x7777;registers.data_bank=0x7e;registers.status=0x24;
            const std::array stops{site[0]+50,site[1]};
            const auto result=cpu.begin_long_task(site[0],registers,stops,512);
            const bool found=scenario>=6;
            if(result.returned || result.stop_address!=stops[found?0:1]
                || registers.x!=0x3400 || registers.y!=(found?target:0)
                || (registers.status&0x30)!=0x20 || registers.stack!=0x1fc
                || registers.data_bank!=0x7e)
                throw std::runtime_error("Native identity lookup failed site/scenario "+std::to_string(site[0])+"/"+std::to_string(scenario));
            ++checks;
        }
        std::cout<<"pickup-identity native-cpu-checks="<<checks<<" register-stack-widths=1 stale-and-reused-rejected=1\n";
        return 0;
    }
    if (!record_path.empty() && !replay_path.empty())
        throw std::runtime_error("Record and replay are mutually exclusive");
    if(!replay_path.empty() && !timed_inputs.empty()) throw std::runtime_error("Replay input cannot be overridden");
    starfox::input::CoopReplay replay;
    if (!replay_path.empty()) replay = starfox::input::load_coop_replay(replay_path, map, manifest);
    std::ofstream recording;
    if (!record_path.empty()) {
        recording.open(record_path);
        if (!recording) throw std::runtime_error("Cannot write input recording");
        recording << "SFE_COOP_INPUT_V1 " << map << ' ' << manifest << '\n';
    }
    if (!fps || fps > 480 || max_ticks > 100000) throw std::runtime_error("Invalid run limits");
    auto game = std::make_unique<starfox::simulation::GameSimulation>(
        rom, symbols, map, std::span<const std::uint8_t>{}, true);
    if(campaign_pack && campaign_pack->route) game->configure_campaign_route(*campaign_pack->route);
    game->set_experience(starfox::simulation::Experience::starfox_ex);
    game->set_timing_mode(starfox::simulation::TimingMode::unlocked_20_fps);
    game->set_presentation_fps(static_cast<std::uint16_t>(fps));
    // Select the native two-human mode, not the one-controller mirrored mode
    // or the CPU wingman. The source strategy performs the actual spawn.
    game->configure_local_players(2);
    // Standard starting-weapon preference, not a permanent upgrade lock.
    // The fault below must prove native wing damage removes this tier.
    if(laser_wing_fault_tick) game->set_default_laser(2);
    // Native EX ship preference, set before gameplay initialization. The
    // observer below verifies that the native spawn actually selected it.
    if(bomb_alternate_ship) game->map().write_native_byte(address("SHPMODE"),1);
    const auto byte = [&](const char* name) {
        const auto value = game->map().peek_ram_byte(address(name));
        if (!value) throw std::runtime_error(std::string("Not mapped RAM: ") + name);
        return *value;
    };
    const auto word = [&](const char* name) {
        const auto value = game->map().peek_ram_word(address(name));
        if (!value) throw std::runtime_error(std::string("Not mapped RAM: ") + name);
        return *value;
    };
    const auto object_base = address("ALBLKS");
    const auto object_size = address("AL_SIZE");
    if (!object_size) throw std::runtime_error("Invalid native object size");
    const auto object_handle = [&](std::uint16_t pointer) -> starfox::simulation::ObjectHandle {
        if (pointer < object_base || (pointer - object_base) % object_size) return 0;
        const auto handle = (pointer - object_base) / object_size + 1U;
        return handle <= game->objects().capacity()
            ? static_cast<starfox::simulation::ObjectHandle>(handle) : 0;
    };
    starfox::timing::RasterPhaseClock clock;
    starfox::simulation::ObjectHandle tracked_p2{};
    std::uint64_t tracked_p2_generation{};
    const auto second_player=[&]() -> starfox::simulation::ObjectHandle {
        const auto handle=object_handle(word("PLAYPTTWO"));
        // Native PLAYPTTWO may retain a pointer after removal. In this fault
        // fixture a recycled slot is never evidence of P2 survival or revival.
        if(tracked_p2 && (handle!=tracked_p2 || !game->objects().is_active(handle)
            || game->objects().generation(handle)!=tracked_p2_generation)) return 0;
        return handle;
    };
    std::array<starfox::input::ButtonMask, 2> previous{};
    const auto first_player = game->player();
    const std::array<std::array<const char*, 13>, 2> target_names{{
        {"BOSS7HATCH_STRAT", "BOSS7LAUNCHERT_STRAT", "BOSS7LAUNCHERB_STRAT", "BOSS7C_STRAT", "BOSS7C2_STRAT", "BOSS7B_STRAT", "BOSS7D_STRAT", "BOSS7E_STRAT", "BOSS7A_STRAT", "BOSS7ALLDEAD_STRAT", "BOSS7ALLDEADA_STRAT", "BOSS7ALLDEADB_STRAT", "BOSS7ALLDEADC_STRAT"},
        {"BOSS7LAUNCHERT_STRAT", "BOSS7LAUNCHERB_STRAT", "BOSS7HATCH_STRAT", "BOSS7C_STRAT", "BOSS7C2_STRAT", "BOSS7B_STRAT", "BOSS7D_STRAT", "BOSS7E_STRAT", "BOSS7A_STRAT", "BOSS7ALLDEAD_STRAT", "BOSS7ALLDEADA_STRAT", "BOSS7ALLDEADB_STRAT", "BOSS7ALLDEADC_STRAT"}}};
    std::array<std::array<std::uint32_t, 13>, 2> target_strategies{};
    for (unsigned player = 0; player < 2; ++player)
        for (unsigned part = 0; part < target_names[player].size(); ++part)
            target_strategies[player][part] = address(target_names[player][part]);
    const auto boss_a_turret=address("BOSS_A_1");
    const auto boss_a_cup=address("BOSS_A_6");
    const auto authored_shape=observed_boss_shape.empty()?0U:address(observed_boss_shape.c_str());
    std::array<std::uint32_t,2> component_shapes{};
    if(!observed_component_shapes.empty()) {
        const auto comma=observed_component_shapes.find(',');
        if(comma==std::string::npos || !observed_boss_shape.empty() || !campaign_pack || !campaign_pack->route
            || !campaign_pack->route->authored_component_meter || campaign_pack->route->missions.size()!=1)
            throw std::runtime_error("Component observation requires LEFT_SHAPE,RIGHT_SHAPE and a single-mission component pack");
        component_shapes={address(observed_component_shapes.substr(0,comma).c_str()),address(observed_component_shapes.substr(comma+1).c_str())};
    }
    const bool observing_custom=authored_shape || component_shapes[0];
    struct ComponentCheck {starfox::simulation::ObjectHandle handle{};std::uint64_t generation{};
        unsigned health{};bool seen{},damaged{},defeated{};};
    std::array<ComponentCheck,2> component_checks{};
    bool component_state_checked{};
    unsigned component_meter_max{},component_meter_checks{};
    unsigned completed_component_groups{};
    bool bomb_verified{};
    const auto target_pickup_strategy=address(upgrade_pickup=="laser"?"ITEM7_STRAT"
        :upgrade_pickup=="wireframe"?"ITEM6_STRAT":"ITEM5_STRAT");
    auto pickup_strategy=pickup_after_wireframe?address("ITEM6_STRAT"):target_pickup_strategy;
    std::string current_upgrade=pickup_after_wireframe?"wireframe":upgrade_pickup;
    const auto upgrade_state=[&] {
        return std::array<unsigned,6>{byte("PSHIPFLAGS2"),byte("PSHIPFLAGS3"),
            byte("PTWOSHIPFLAGS2"),byte("SHIELDUP"),byte("SHIELDUPTWO"),byte("CURR_SHIP")};
    };
    bool pickup_before_restored{},pickup_seen_ahead{};
    std::array<unsigned,2> pickup_initial_bombs{};
    std::array<unsigned,6> pickup_initial_upgrade{};
    std::array<std::array<int,2>,2> pickup_previous_positions{};
    std::array<bool,2> pickup_position_known{};
    starfox::simulation::ObjectHandle previous_pickup_handle{};
    std::uint64_t previous_pickup_generation{};
    int previous_pickup_z{};
    bool component_group_complete{};
    if(!observed_boss_shape.empty() && (!campaign_pack || !campaign_pack->route))
        throw std::runtime_error("Authored boss observation requires a routed fixture");
    starfox::simulation::ObjectHandle authored_handle{};
    std::uint64_t authored_generation{};
    unsigned authored_health{},authored_path=65536;
    bool authored_seen{},authored_damage{},authored_defeated{},authored_state_checked{};
    unsigned authored_meter_checks{},authored_meter_max{};
    auto authored_mission=game->campaign_mission();
    unsigned long ticks{};
    unsigned long both_active_ticks{}, both_alive_ticks{}, independent_input_ticks{};
    std::array<unsigned long, 2> movement_ticks{};
    bool boss_seen{}, boss_health_dropped{}, boss_defeated{}, results_seen{};
    bool route_state_checked=false;
    struct MissionCheck {std::uint32_t alive{},independent{};bool boss{},defeated{},results{},authored_state{};};
    std::vector<MissionCheck> mission_checks(campaign_pack && campaign_pack->route?campaign_pack->route->missions.size():0);
    unsigned previous_boss_health{};
    unsigned paused_ticks{};
    bool pause_started{}, pause_completed{};
    std::vector<std::uint8_t> paused_objects;
    std::cout << "tick,flow,p1,p1x,p1y,p2,p2x,p2y,p2hp,lives1,lives2,boss,maxboss,level_finished,map_cursor,state_checksum\n";
    const auto state_checksum = [&] {
        // Non-cryptographic replay checksum over canonical serialization,
        // excluding presentation settings. Never hash padded C++ structs.
        std::uint64_t checksum = 14695981039346656037ULL;
        for (const auto& state : {game->objects().save_state(), game->map().save_state()})
            for (const auto byte : state) checksum = (checksum ^ byte) * 1099511628211ULL;
        return checksum;
    };
    const auto check_laser_fire=[&](unsigned tier) {
        const auto saved=game->save_state();
        for(unsigned player=0;player<2;++player) {
            auto branch=game->restored_state(saved);
            const auto p2=branch->map().peek_ram_word(address("PLAYPTTWO"));
            if(!p2) throw std::runtime_error("Missing P2 pointer in firing branch");
            const auto shooter=player?object_handle(*p2):branch->player();
            const auto weapon=branch->map().peek_ram_byte(address(player?"WEAPONNUMBERPTWO":"WEAPONNUMBERPONE"));
            if(!weapon || *weapon || !branch->objects().is_active(shooter))
                throw std::runtime_error("Shared laser firing check requires both default weapons and active players");
            const auto initial=address(tier==2?"PBEAM_ISTRAT":"PELASER_ISTRAT");
            const auto active=address(tier==2?"PBEAM_STRAT":"PELASER_STRAT");
            const auto damage=address(tier==2?"PLAYERBEAMAP":"ELASERAP");
            unsigned maximum_burst{},initialized{};
            for(unsigned step=0;step<12;++step) {
                std::vector<std::uint64_t> generations(branch->objects().capacity()+1);
                for(const auto handle:branch->objects().active_handles()) generations[handle]=branch->objects().generation(handle);
                do {branch->present_frame();} while(!branch->logic_tick_ready());
                std::array<starfox::input::TickInput,2> inputs{};
                if(step) inputs[player]={starfox::input::y,static_cast<starfox::input::ButtonMask>(step==1?starfox::input::y:0),0};
                else for(auto& input:inputs) input.released=0xffff;
                const std::array secondary{inputs[1]};branch->set_secondary_inputs(secondary);
                static_cast<void>(branch->tick(inputs[0]));
                unsigned born{};
                for(const auto handle:branch->objects().active_handles()) {
                    const auto& shot=branch->objects().at(handle);
                    if(shot.immune_object!=shooter && shot.fire_object!=shooter) continue;
                    if(shot.strategy_address!=initial && shot.strategy_address!=active) continue;
                    if(branch->objects().generation(handle)!=generations[handle]) ++born;
                    if(shot.strategy_address==active && shot.attack_power==damage) ++initialized;
                }
                maximum_burst=std::max(maximum_burst,born);
            }
            std::cerr<<"laser-fire tier="<<tier<<" player="<<player+1<<" burst="<<maximum_burst
                <<" initialized="<<initialized<<" attack-power="<<damage<<'\n';
            if(maximum_burst!=(tier?2u:1u) || !initialized)
                throw std::runtime_error("Shared laser firing did not produce the expected owned projectiles");
            ++laser_fire_checks;
        }
        if(game->save_state()!=saved) throw std::runtime_error("Firing branches changed the main simulation");
    };
    const auto check_shields=[&] {
        const auto saved=game->save_state();
        for(unsigned player=0;player<2;++player) {
            auto branch=game->restored_state(saved);
            const auto read=[&](const char* name){return branch->map().read_native_byte(address(name));};
            const auto p2=object_handle(branch->map().read_native_word(address("PLAYPTTWO")));
            const auto target=player?p2:branch->player();
            const auto body=player?p2:object_handle(branch->map().read_native_word(address("PCBOXOBJ_B")));
            if(!branch->objects().is_active(target) || !branch->objects().is_active(body))
                throw std::runtime_error("Missing shield collision target");
            const auto hp=branch->objects().at(body).health;
            const auto counter=player?"PTWONUMHITS":"PNUMHITS";
            const auto other_counter=player?"PNUMHITS":"PTWONUMHITS";
            const auto flags=player?"PTWOSHIPFLAGS2":"PSHIPFLAGS2";
            const auto mask=address(player?"PTWOSF2_WIRESHIP":"PSF2_WIRESHIP");
            const auto other_flags=player?"PSHIPFLAGS2":"PTWOSHIPFLAGS2";
            const auto other_mask=address(player?"PSF2_WIRESHIP":"PTWOSF2_WIRESHIP");
            const auto obstacle=branch->objects().allocate_after();
            if(!obstacle || read(counter) || read(other_counter) || !(read(flags)&mask))
                throw std::runtime_error("Shield branch requires fresh shields and a contact object");
            branch->objects().at(obstacle).health=1;
            branch->objects().at(obstacle).attack_power=8;
            for(unsigned hit=1;hit<=3;++hit) {
                branch->objects().at(target).collision_object=obstacle;
                branch->objects().at(body).collision_count=1;
                branch->map().call_native_object_routine(address(player?"PLAYERTWOCOL_ISTRAT":"PLAYERCOLL_ISTRAT"),
                    target,0x7e,0x24,1'000'000);
                if(!player) {
                    branch->objects().at(body).collision_object=obstacle;
                    branch->map().call_native_object_routine(address("PCOLB_ISTRAT"),body,0x7e,0x24,1'000'000);
                }
                std::cerr<<"shield-contact player="<<player+1<<" hit="<<hit<<" count="<<unsigned(read(counter))
                    <<" hp="<<unsigned(branch->objects().at(body).health)<<'\n';
                if(read(counter)!=hit || read(other_counter) || branch->objects().at(body).health!=hp)
                    throw std::runtime_error("Native shield contact did not isolate hit accounting and protect health");
            }
            static_cast<void>(branch->objects().remove(obstacle));
            unsigned expired_at{};
            for(unsigned step=1;step<=60;++step) {
                do {branch->present_frame();} while(!branch->logic_tick_ready());
                const std::array<starfox::input::TickInput,1> secondary{};branch->set_secondary_inputs(secondary);
                static_cast<void>(branch->tick({}));
                if(!(read(flags)&mask)) {expired_at=step;break;}
            }
            const auto shape=branch->objects().at(target).shape;
            std::cerr<<"shield-expiry player="<<player+1<<" steps="<<expired_at<<" shape="<<std::hex<<shape<<std::dec<<'\n';
            if(!expired_at || read(player?"SHIELDUPTWO":"SHIELDUP") || !(read(other_flags)&other_mask)
                || (player?shape!=address("PLAYERTWO1"):read("CURR_SHIP")!=0))
                throw std::runtime_error("Native shield expiry did not restore the selected ship independently");
            // Positive damage control: the same AP contact must hurt after expiry.
            const auto damage_object=branch->objects().allocate_after();
            if(!damage_object) throw std::runtime_error("No slot for unshielded damage control");
            branch->objects().at(damage_object).health=1;
            branch->objects().at(damage_object).attack_power=8;
            const auto unshielded_hp=branch->objects().at(body).health;
            branch->objects().at(body).collision_object=damage_object;
            branch->objects().at(body).collision_count=1;
            branch->map().call_native_object_routine(address(player?"PLAYERTWOCOL_ISTRAT":"PCOLB_ISTRAT"),
                body,0x7e,0x24,1'000'000);
            const auto damaged_hp=branch->objects().at(body).health;
            std::cerr<<"shield-damage-control player="<<player+1<<" hp="<<unsigned(unshielded_hp)
                <<"->"<<unsigned(damaged_hp)<<'\n';
            if(damaged_hp>=unshielded_hp) throw std::runtime_error("Unshielded contact did not damage the native target");
            static_cast<void>(branch->objects().remove(damage_object));
            const auto supply=branch->objects().allocate_after();
            if(!supply) throw std::runtime_error("No slot for shield restoration contact");
            auto& item=branch->objects().at(supply);
            const auto& collector=branch->objects().at(target);
            item.shape=static_cast<std::uint16_t>(address("ITEM_6"));
            item.strategy_address=address("ITEM6_STRAT");
            item.world_x=collector.world_x;item.world_y=collector.world_y;item.world_z=collector.world_z;
            branch->map().call_native_object_routine(address("ITEM6_STRAT"),supply,0x7e,0x24,1'000'000);
            if(read(counter) || read(other_counter) || !(read(flags)&mask) || !(read(other_flags)&other_mask)
                || read("SHIELDUP")!=1 || read("SHIELDUPTWO")!=1 || read("CURR_SHIP")!=1
                || branch->objects().at(p2).shape!=address("WIREPLAYERTWO"))
                throw std::runtime_error("Native wireframe pickup did not restore both shields and reset hit counters");
            std::cerr<<"shield-restored collector="<<player+1<<" counters=0,0 shields=1,1 models=wire\n";
            const auto state=branch->save_state();branch=branch->restored_state(state);
            if(branch->save_state()!=state) throw std::runtime_error("Shield expiry state round-trip mismatch");
            ++wireframe_shield_checks;
        }
        if(game->save_state()!=saved) throw std::runtime_error("Shield branches changed the main simulation");
    };
    for (unsigned long frame = 0; ticks < max_ticks && frame < max_ticks * fps; ++frame) {
        if (schedule_stalls && frame % 127 == 126) continue;
        auto batch = clock.advance(static_cast<std::uint32_t>(fps));
        if (schedule_stalls && frame % 211 == 210) {
            for (unsigned delayed = 0; delayed < 11; ++delayed) {
                const auto recovered = clock.advance(static_cast<std::uint32_t>(fps));
                batch.video_phases += recovered.video_phases;
                batch.phase_fraction = recovered.phase_fraction;
            }
        }
        for (unsigned phase = 0; phase < batch.video_phases && ticks < max_ticks; ++phase) {
            game->present_frame();
            if (!game->logic_tick_ready()) continue;
            std::array<starfox::input::ButtonMask, 2> held{};
            if (!replay_path.empty()) {
                if (ticks >= replay.size()) throw std::runtime_error("Replay ended before the stage");
                held = replay[ticks];
            } else {
            if (ticks > 200) {
                if (ticks % 6 != 5) held.fill(starfox::input::y);
                // Deliberately different movement proves routing reaches ships.
                if (ticks >= 300 && ticks < 320) held[0] |= starfox::input::left;
                if (ticks >= 300 && ticks < 320) held[1] |= starfox::input::right;
                if (ticks >= 340 && ticks < 360) held[0] |= starfox::input::right;
                if (ticks >= 340 && ticks < 360) held[1] |= starfox::input::left;
            }
            if (ticks >= 400) {
                const std::array handles{first_player, second_player()};
                for (unsigned player = 0; player < 2; ++player) {
                    if (!game->objects().is_active(handles[player])) continue;
                    const auto& ship = game->objects().at(handles[player]);
                    int target_x = player ? 60 : -60;
                    int target_y = -150;
                    bool found_target = false;
                    int target_z = ship.world_z;
                    for (const auto strategy : target_strategies[player]) {
                        for (const auto handle : game->objects().active_handles()) {
                            const auto& target = game->objects().at(handle);
                            if (target.strategy_address != strategy || !target.health) continue;
                            target_x = target.world_x;
                            target_y = target.world_y;
                            target_z = target.world_z;
                            found_target = true;
                            break;
                        }
                        if (found_target) break;
                    }
                    if(!found_target) {
                        // BOSSA exposes three turrets and moving cups in native
                        // phases. Aim only at visible, damageable parts; do not
                        // alter HP, invulnerability, collision or phase state.
                        int best=2'000'000;
                        for(const auto handle:game->objects().active_handles()) {
                            const auto& target=game->objects().at(handle);
                            if((target.shape!=boss_a_turret && target.shape!=boss_a_cup && (!authored_shape || target.shape!=authored_shape)
                                && (!component_shapes[0] || (target.shape!=component_shapes[0] && target.shape!=component_shapes[1])))
                                || !target.health || target.health==255) continue;
                            const auto flag=[&](unsigned bit){return (target.strategy_flags[bit/8]&(1U<<(bit%8)))!=0;};
                            if(flag(8) || flag(21) || flag(27)) continue;
                            const auto dz=static_cast<std::int16_t>(target.world_z-ship.world_z);
                            if(dz<=0) continue;
                            const int score=(target.shape==boss_a_cup?0:1'000'000)
                                +std::abs(int(target.world_x)-(player?240:-240))+dz;
                            if(score>=best) continue;
                            best=score;target_x=target.world_x;target_y=target.world_y;target_z=target.world_z;found_target=true;
                        }
                    }
                    if (found_target) {
                        // Weapon yaw has the opposite sign to world-X offset.
                        // Aim using angles: distant weak points lie outside the
                        // player's movement box. Input changes both aim and position.
                        const int dz = static_cast<std::int16_t>(target_z - ship.world_z);
                        if (dz > 0) {
                            constexpr double angle_units = 256.0 / (2.0 * 3.141592653589793);
                            const double yaw = -std::atan2(double(target_x - ship.world_x), double(dz)) * angle_units;
                            const double pitch = std::atan2(double(target_y - ship.world_y), double(dz)) * angle_units;
                            const int current_yaw = static_cast<std::int8_t>(ship.rotation_y);
                            const int current_pitch = static_cast<std::int8_t>(ship.rotation_x);
                            if (current_yaw < yaw - 0.5) held[player] |= starfox::input::left;
                            if (current_yaw > yaw + 0.5) held[player] |= starfox::input::right;
                            if (current_pitch < pitch - 0.5) held[player] |= starfox::input::up;
                            if (current_pitch > pitch + 0.5) held[player] |= starfox::input::down;
                        }
                    } else {
                        if (ship.world_x < target_x - 12) held[player] |= starfox::input::right;
                        if (ship.world_x > target_x + 12) held[player] |= starfox::input::left;
                        if (ship.world_y < target_y - 12) held[player] |= starfox::input::up;
                        if (ship.world_y > target_y + 12) held[player] |= starfox::input::down;
                    }
                }
            }
            }
            for(const auto& press:timed_inputs) if(press.tick==ticks)
                held[press.player-1]|=static_cast<starfox::input::ButtonMask>(press.buttons);
            if (pause_check && replay_path.empty()) {
                if (game->paused()) {
                    held = {};
                    if (paused_ticks >= 100) held[0] = starfox::input::start;
                } else if (!pause_started && ticks >= 800 && ticks % 20 == 0) {
                    held = {starfox::input::start, 0};
                }
            }
            if(replay_path.empty() && game->campaign_active() && game->stage_results_state().active)
                held[0]=ticks%20==0?starfox::input::start:0;
            if(laser_wing_fault_tick && ticks==*laser_wing_fault_tick) {
                const auto wing=object_handle(word("PCBOXOBJ_LW"));
                if(!game->objects().is_active(wing) || !game->objects().at(wing).health
                    || (byte("PSHIPFLAGS")&address("PSF_BRKLWING"))
                    || !(byte("PSHIPFLAGS2")&address("PSF2_DOUBLASER"))
                    || !(byte("PSHIPFLAGS3")&address("PSF3_BEAMBALL")))
                    throw std::runtime_error("Wing fault requires an intact wing and the starting beam tier");
                game->objects().at(wing).health=0;wing_fault_injected=true;
                std::cerr<<"wing-fault injected-left-hp-zero tick="<<ticks<<" starting-beam=1\n";
            }
            if(std::find(bomb_p2_knockout_ticks.begin(),bomb_p2_knockout_ticks.end(),ticks)!=bomb_p2_knockout_ticks.end()) {
                const auto p2=second_player();
                if(!game->objects().is_active(p2) || !game->objects().at(p2).health)
                    throw std::runtime_error("P2 knockout requires a living native player");
                tracked_p2=p2;tracked_p2_generation=game->objects().generation(p2);
                bomb_p2_lives_before=byte("LIVESTWO");
                if(!bomb_p2_lives_before) throw std::runtime_error("P2 knockout requires a remaining life");
                ++bomb_p2_knockouts;bomb_p2_dead_seen=false;bomb_p2_revived=false;
                // Explicit test fault: let the native zero-HP death handler
                // own lives, delay, respawn and resources. Never write those.
                game->objects().at(p2).health=0;
                std::cerr<<"p2-knockout injected-health-zero tick="<<ticks<<'\n';
            }
            starfox::simulation::ObjectHandle pickup_handle{};
            std::uint64_t pickup_generation{};
            std::array<bool,2> pickup_near{};
            std::array<unsigned,2> bombs_before{};
            std::array<std::array<int,3>,2> pickup_deltas{};
            int pickup_step_z{};
            std::array<unsigned,6> upgrade_before{};
            const auto pickup_p2_dead_before=byte("PTWODEAD");
            const auto pickup_p2_hits_before=byte("PTWONUMHITS");
            bool repair_present_before{};
            if(laser_wing_fault_tick && !wing_repair_started)
                for(const auto handle:game->objects().active_handles()) {
                    const auto strategy=game->objects().at(handle).strategy_address;
                    repair_present_before|=strategy==address("RIPAIR_ISTRAT") || strategy==address("RIPAIR_STRAT");
                }
            if(bomb_pickup_player && !bomb_verified) {
                if(!current_upgrade.empty()) upgrade_before=upgrade_state();
                bombs_before={word("SPECWEPCNTONE"),word("SPECCNTTWO")};
                for(const auto handle:game->objects().active_handles()) {
                    const auto& item=game->objects().at(handle);
                    if(item.strategy_address!=pickup_strategy) continue;
                    if(bomb_outcome=="absent") throw std::runtime_error("Unexpected native bomb pickup in absent-supply fixture");
                    pickup_handle=handle;pickup_generation=game->objects().generation(handle);
                    if(handle==previous_pickup_handle && pickup_generation==previous_pickup_generation)
                        pickup_step_z=std::abs(static_cast<std::int16_t>(item.world_z-previous_pickup_z));
                    previous_pickup_handle=handle;previous_pickup_generation=pickup_generation;previous_pickup_z=item.world_z;
                    if(!pickup_before_restored) {pickup_initial_bombs=bombs_before;pickup_initial_upgrade=upgrade_before;}
                    const std::array ships{first_player,second_player()};
                    for(unsigned player=0;player<2;++player) {
                        if(!game->objects().is_active(ships[player])) continue;
                        const auto& ship=game->objects().at(ships[player]);
                        if(pickup_after_wireframe && wireframe_phase_done && player==1
                            && ship.shape!=address("WIREPLAYERTWO"))
                            throw std::runtime_error("P2 was not still wireframe at the second pickup");
                        if(bomb_alternate_ship && player==1 && ship.shape!=address("PLAYER2SHPARWING"))
                            throw std::runtime_error("Alternate P2 ship was not spawned by native initialization");
                        const int dx=static_cast<std::int16_t>(item.world_x-ship.world_x);
                        const int dy=static_cast<std::int16_t>(item.world_y-ship.world_y);
                        const int dz=static_cast<std::int16_t>(item.world_z-ship.world_z);
                        pickup_deltas[player]={dx,dy,dz};
                        pickup_near[player]=std::abs(dx)<=60 && std::abs(dy)<=60 && std::abs(dz)<=120;
                        if(replay_path.empty()) {
                            held[player]=0;
                            const int target_x=bomb_outcome=="miss"?(player==0?-350:350)
                                :player+1==bomb_pickup_player?item.world_x:(bomb_pickup_player==1?350:-350);
                            const int predicted_x=ship.world_x+(pickup_position_known[player]?(ship.world_x-pickup_previous_positions[player][0])*4:0);
                            const int predicted_y=ship.world_y+(pickup_position_known[player]?(ship.world_y-pickup_previous_positions[player][1])*4:0);
                            if(predicted_x<target_x-12) held[player]|=starfox::input::right;
                            if(predicted_x>target_x+12) held[player]|=starfox::input::left;
                            const auto toward_positive_y=player==0 && bomb_p2_removed?starfox::input::up:starfox::input::down;
                            const auto toward_negative_y=player==0 && bomb_p2_removed?starfox::input::down:starfox::input::up;
                            if(predicted_y<item.world_y-12) held[player]|=toward_positive_y;
                            if(predicted_y>item.world_y+12) held[player]|=toward_negative_y;
                        }
                        pickup_previous_positions[player]={ship.world_x,ship.world_y};pickup_position_known[player]=true;
                        if(ticks%20==0) std::cerr<<"pickup-approach tick="<<ticks<<" player="<<player+1
                            <<" delta="<<dx<<','<<dy<<','<<dz<<" bombs="<<bombs_before[player]
                            <<" hp="<<unsigned(ship.health)<<" p2-dead="<<unsigned(byte("PTWODEAD"))
                            <<" shape="<<std::hex<<ship.shape<<std::dec<<'\n';
                    }
                    pickup_seen_ahead|=pickup_deltas[0][2]>200 && pickup_deltas[1][2]>200;
                    break;
                }
            }
            if(pickup_handle && !pickup_before_restored) {
                if(laser_progression && current_upgrade=="laser" && laser_collections==0
                    && !laser_initial_fire_checked && (!laser_wing_fault_tick || wing_repaired)) {
                    check_laser_fire(0);laser_initial_fire_checked=true;
                }
                if(!current_upgrade.empty()) {
                    std::cerr<<"upgrade-before kind="<<current_upgrade<<" flags2,flags3,p2flags2,shield1,shield2,ship=";
                    for(const auto value:upgrade_before) std::cerr<<value<<',';
                    std::cerr<<'\n';
                }
                const auto saved=game->save_state();game=game->restored_state(saved);
                if(game->save_state()!=saved) throw std::runtime_error("Pre-pickup state round-trip mismatch");
                pickup_before_restored=true;
                std::cerr<<"pickup-before state-roundtrip=1 tick="<<ticks<<'\n';
            }
            if(bomb_pickup_player) for(const auto& press:timed_inputs) if(press.tick==ticks)
                held[press.player-1]=static_cast<starfox::input::ButtonMask>(press.buttons);
            if (recording.is_open()) recording << ticks << ' ' << held[0] << ' ' << held[1] << '\n';
            const std::array before_handles{first_player, second_player()};
            std::array<starfox::simulation::GameObject, 2> before_objects{};
            std::array<std::uint64_t, 2> before_generations{};
            for (unsigned player = 0; player < 2; ++player) {
                if (!game->objects().is_active(before_handles[player])) continue;
                before_objects[player] = game->objects().at(before_handles[player]);
                before_generations[player] = game->objects().generation(before_handles[player]);
            }
            const auto input = [&](unsigned player) {
                return starfox::input::TickInput{held[player],
                    static_cast<starfox::input::ButtonMask>(held[player] & ~previous[player]),
                    static_cast<starfox::input::ButtonMask>(previous[player] & ~held[player])};
            };
            const std::array secondary{input(1)};
            game->set_secondary_inputs(secondary);
            const bool was_paused = game->paused();
            static_cast<void>(game->tick(input(0)));
            if(wing_fault_injected) {
                const auto broken=byte("PSHIPFLAGS")&(address("PSF_BRKLWING")|address("PSF_BRKRWING"));
                if(!wing_broken_seen && (broken&address("PSF_BRKLWING"))) {
                    wing_broken_seen=true;
                    std::cerr<<"wing-native-broken tick="<<ticks+1<<'\n';
                }
                if(wing_broken_seen && !wing_upgrade_lost
                    && !(byte("PSHIPFLAGS2")&address("PSF2_DOUBLASER"))
                    && !(byte("PSHIPFLAGS3")&address("PSF3_BEAMBALL"))) {
                    wing_upgrade_lost=true;
                    std::cerr<<"wing-native-upgrade-lost tick="<<ticks+1<<" shared-tier=0\n";
                }
                if(wing_repair_started && !wing_repaired && !broken) {
                    for(const auto* name:{"PCBOXOBJ_LW","PCBOXOBJ_RW"}) {
                        const auto wing=object_handle(word(name));
                        if(!game->objects().is_active(wing) || !game->objects().at(wing).health
                            || game->objects().at(wing).health!=byte("PLAYERW_HP"))
                            throw std::runtime_error("Repair cleared wing flags without restoring native wing health");
                    }
                    if((byte("PSHIPFLAGS2")&address("PSF2_DOUBLASER")) || (byte("PSHIPFLAGS3")&address("PSF3_BEAMBALL")))
                        throw std::runtime_error("Wing-repair pickup unexpectedly advanced the laser tier");
                    wing_repaired=true;
                    std::cerr<<"wing-native-repaired tick="<<ticks+1<<" both-wings-full=1 tier=0\n";
                    const auto saved=game->save_state();game=game->restored_state(saved);
                    if(game->save_state()!=saved) throw std::runtime_error("Wing-repair state round-trip mismatch");
                    if(laser_progression && !laser_initial_fire_checked) {
                        check_laser_fire(0);laser_initial_fire_checked=true;
                    }
                }
            }
            if(bomb_p2_knockouts) {
                const auto p2=second_player();
                const bool dead=game->objects().is_active(p2) && !game->objects().at(p2).health && byte("PTWODEAD");
                const bool removed=!game->objects().is_active(tracked_p2)
                    || game->objects().generation(tracked_p2)!=tracked_p2_generation;
                if(!p2 && !removed) throw std::runtime_error("P2 pointer changed while its original object remained active");
                if((dead || removed) && !bomb_p2_dead_seen) {
                    if(byte("LIVESTWO")+1U!=bomb_p2_lives_before)
                        throw std::runtime_error("Native P2 death did not consume exactly one life");
                    bomb_p2_dead_seen=true;++bomb_p2_deaths;
                    std::cerr<<"p2-native-dead tick="<<ticks+1<<" lives="<<unsigned(byte("LIVESTWO"))<<'\n';
                }
                if(removed && !bomb_p2_removed) {
                    if(byte("LIVESTWO")) throw std::runtime_error("P2 disappeared with lives remaining");
                    bomb_p2_removed=true;std::cerr<<"p2-native-removed tick="<<ticks+1<<" lives=0 generation-retired=1\n";
                }
                if(bomb_p2_removed && !bomb_p2_slot_reused && game->objects().is_active(tracked_p2)) {
                    bomb_p2_slot_reused=true;
                    std::cerr<<"p2-retired-slot-reused tick="<<ticks+1<<" shape="<<std::hex
                        <<game->objects().at(tracked_p2).shape<<std::dec<<" counted-as-player=0\n";
                }
                if(bomb_p2_dead_seen && !bomb_p2_revived && game->objects().is_active(p2)
                    && game->objects().at(p2).health>0 && !byte("PTWODEAD")) {
                    bomb_p2_revived=true;++bomb_p2_revivals;std::cerr<<"p2-native-revived tick="<<ticks+1<<'\n';
                }
            }
            if(bomb_pickup_player && pickup_handle && !current_upgrade.empty()) {
                const auto after=upgrade_state();
                const bool item_changed=!game->objects().is_active(pickup_handle)
                    || game->objects().generation(pickup_handle)!=pickup_generation
                    || game->objects().at(pickup_handle).strategy_address!=pickup_strategy;
                const bool same_item=game->objects().is_active(pickup_handle)
                    && game->objects().generation(pickup_handle)==pickup_generation;
                const bool flash=same_item
                    && game->objects().at(pickup_handle).strategy_address==address("FLASHPLAYER_STRAT");
                // FLASHPLAYER_ISTRAT removes immediately when CURR_SHIP is
                // nonzero. Require reward and isolated contact in either case.
                const bool transformed_removal=!same_item && upgrade_before[5]!=0;
                const auto double_mask=address("PSF2_DOUBLASER"),beam_mask=address("PSF3_BEAMBALL");
                const auto wire_mask=address("PSF2_WIRESHIP"),wire_two_mask=address("PTWOSF2_WIRESHIP");
                // Verify native reward state, not merely disappearance. These
                // flags do not by themselves establish projectile or shield behavior.
                bool laser_reward=!(upgrade_before[0]&double_mask)?(after[0]&double_mask)!=0
                    :!(upgrade_before[1]&beam_mask) && (after[1]&beam_mask);
                if(laser_progression && current_upgrade=="laser") {
                    const auto before_tier=(upgrade_before[1]&beam_mask)?2u:(upgrade_before[0]&double_mask)?1u:0u;
                    const auto after_tier=(after[1]&beam_mask)?2u:(after[0]&double_mask)?1u:0u;
                    laser_reward=before_tier==std::min(laser_collections,2u)
                        && after_tier==std::min(laser_collections+1,2u)
                        && (laser_collections<2 || (after[0]==upgrade_before[0] && after[1]==upgrade_before[1]));
                }
                const bool repair_expected=laser_wing_fault_tick && !wing_repair_started;
                bool repair_reward{};
                if(repair_expected && item_changed && wing_broken_seen && wing_upgrade_lost && !repair_present_before
                    && !(upgrade_before[0]&double_mask) && !(upgrade_before[1]&beam_mask)
                    && !(after[0]&double_mask) && !(after[1]&beam_mask)) {
                    for(const auto handle:game->objects().active_handles()) {
                        const auto strategy=game->objects().at(handle).strategy_address;
                        repair_reward|=strategy==address("RIPAIR_ISTRAT") || strategy==address("RIPAIR_STRAT");
                    }
                }
                if(repair_expected) laser_reward=repair_reward;
                const bool wire_before=wireframe_repeat && wireframe_collections==1
                    ? (upgrade_before[0]&wire_mask) && (upgrade_before[2]&wire_two_mask)
                    : !(upgrade_before[0]&wire_mask) && !(upgrade_before[2]&wire_two_mask);
                const bool wire_p2_reward=pickup_p2_dead_before==1
                    ? after[2]==upgrade_before[2] && after[4]==upgrade_before[4] && byte("PTWONUMHITS")==pickup_p2_hits_before
                    : (after[2]&wire_two_mask) && after[4]==1 && !byte("PTWONUMHITS");
                const bool wire_reward=wire_before && (after[0]&wire_mask) && after[3]==1
                    && !byte("PNUMHITS") && wire_p2_reward;
                const auto upgrade_p2=second_player();
                const bool wire_model=pickup_p2_dead_before==1
                    ? (!upgrade_p2 || (!game->objects().at(upgrade_p2).health
                        && game->objects().at(upgrade_p2).shape==before_objects[1].shape))
                    : game->objects().is_active(upgrade_p2) && game->objects().at(upgrade_p2).shape==address("WIREPLAYERTWO");
                if(item_changed) {
                    std::cerr<<"upgrade-transition kind="<<current_upgrade<<" tick="<<ticks+1<<" before=";
                    for(const auto value:upgrade_before) std::cerr<<value<<',';
                    std::cerr<<" after=";for(const auto value:after) std::cerr<<value<<',';
                    const auto p2=second_player();
                    std::cerr<<" p2-shape="<<std::hex<<(game->objects().is_active(p2)?game->objects().at(p2).shape:0)
                        <<" expected-wire-shape="<<address("WIREPLAYERTWO")<<std::dec<<'\n';
                }
                if(bomb_outcome=="miss") {
                    if(flash || after!=pickup_initial_upgrade)
                        throw std::runtime_error("Missed upgrade unexpectedly changed native upgrade state");
                    if(!item_changed && pickup_seen_ahead && pickup_deltas[0][2]<-200 && pickup_deltas[1][2]<-200) {
                        bomb_verified=true;
                        std::cerr<<"upgrade-missed kind="<<current_upgrade<<" tick="<<ticks+1<<" native-state-unchanged=1\n";
                    }
                }
                if(bomb_outcome=="collect" && item_changed && (current_upgrade=="laser"?((flash || transformed_removal) && laser_reward):(wire_reward && wire_model))) {
                    for(unsigned player=0;player<2;++player) {
                        if(!game->objects().is_active(before_handles[player])
                            || game->objects().generation(before_handles[player])!=before_generations[player]) continue;
                        const auto& ship=game->objects().at(before_handles[player]);
                        const auto& before=before_objects[player];const auto [dx,dy,dz]=pickup_deltas[player];
                        pickup_near[player]|=std::abs(dx)<=60+std::abs(int(ship.world_x)-before.world_x)
                            && std::abs(dy)<=60+std::abs(int(ship.world_y)-before.world_y)
                            && std::abs(dz)<=120+pickup_step_z+std::abs(int(ship.world_z)-before.world_z);
                        std::cerr<<"upgrade-contact tick="<<ticks+1<<" player="<<player+1
                            <<" before-delta="<<dx<<','<<dy<<','<<dz<<'\n';
                    }
                    if(!pickup_near[bomb_pickup_player-1] || pickup_near[2-bomb_pickup_player])
                        throw std::runtime_error("Upgrade reward without isolated intended collector contact");
                    if(!upgrade_pickup.empty() && bomb_p2_knockouts) {
                        const auto p2=second_player();
                        if(bomb_p2_expect_removed) {
                            if(!bomb_p2_removed || p2 || byte("LIVESTWO"))
                                throw std::runtime_error("Upgrade occurred before P2 removal or resurrected P2");
                        } else if(!bomb_p2_dead_seen || bomb_p2_revived || !byte("PTWODEAD")
                            || !game->objects().is_active(p2) || game->objects().at(p2).health)
                            throw std::runtime_error("Upgrade did not preserve the native P2 death delay");
                        std::cerr<<"upgrade-p2-lifecycle kind="<<upgrade_pickup<<" removed="<<bomb_p2_expect_removed
                            <<" dead="<<unsigned(byte("PTWODEAD"))<<" p2-flags="<<after[2]<<" p2-shield="<<after[4]<<'\n';
                    }
                    bomb_verified=true;
                    const auto saved=game->save_state();game=game->restored_state(saved);
                    if(game->save_state()!=saved) throw std::runtime_error("Post-upgrade state round-trip mismatch");
                    std::cerr<<"upgrade-collected kind="<<current_upgrade<<" player="<<bomb_pickup_player
                        <<" tick="<<ticks+1<<" native-reward=1 state-roundtrip=1\n";
                    if(current_upgrade=="wireframe") {
                        ++wireframe_collections;
                        if(check_wireframe_shields && wireframe_collections==1) check_shields();
                        if(wireframe_repeat) std::cerr<<"wireframe-repeat collected="<<wireframe_collections<<" counters=0,0\n";
                    }
                    if(repair_expected) {
                        wing_repair_started=true;
                        std::cerr<<"wing-repair-priority tick="<<ticks+1<<" craft-spawned=1 laser-tier=0\n";
                    } else if(laser_progression && current_upgrade=="laser") {
                        ++laser_collections;
                        if(laser_collections<3) check_laser_fire(laser_collections);
                        std::cerr<<"laser-progression collected="<<laser_collections<<" maximum="<<(laser_collections==3)<<'\n';
                    }
                }
            }
            if(bomb_pickup_player && pickup_handle && current_upgrade.empty()) {
                const std::array<unsigned,2> bombs_after{word("SPECWEPCNTONE"),word("SPECCNTTWO")};
                const bool item_changed=!game->objects().is_active(pickup_handle)
                    || game->objects().generation(pickup_handle)!=pickup_generation
                    || game->objects().at(pickup_handle).strategy_address!=address("ITEM5_STRAT");
                const bool collection_flash=game->objects().is_active(pickup_handle)
                    && game->objects().generation(pickup_handle)==pickup_generation
                    && game->objects().at(pickup_handle).strategy_address==address("FLASHPLAYER_STRAT");
                const bool shared_reward=bombs_after[0]==bombs_before[0]+1 && bombs_after[1]==bombs_before[1]+1;
                if(item_changed && bomb_p2_expect_removed)
                    std::cerr<<"removed-p2-pickup-transition tick="<<ticks+1<<" counts="<<bombs_before[0]<<','<<bombs_before[1]
                        <<"->"<<bombs_after[0]<<','<<bombs_after[1]<<" p2-activated="<<unsigned(byte("PLAYERTWOACTIVATED"))<<'\n';
                const bool capped_reward=(bombs_before[0]==5 || bombs_before[1]==5)
                    && bombs_after[0]==std::min(5u,bombs_before[0]+1)
                    && bombs_after[1]==std::min(5u,bombs_before[1]+1);
                if(bomb_outcome=="miss") {
                    if(collection_flash || bombs_after!=pickup_initial_bombs)
                        throw std::runtime_error("Missed bomb unexpectedly collected or changed resources");
                    if(!item_changed && pickup_seen_ahead && pickup_deltas[0][2]<-200 && pickup_deltas[1][2]<-200) {
                        bomb_verified=true; // Expected outcome verified, not a collection.
                        std::cerr<<"bomb-missed tick="<<ticks+1<<" counts="<<bombs_after[0]<<','<<bombs_after[1]<<'\n';
                    }
                }
                if((bomb_outcome=="collect" && item_changed && shared_reward)
                    || (bomb_outcome=="capped" && collection_flash && capped_reward)) {
                    // Collection changes the item into a player flash, which
                    // can relocate it. Use the pre-collection neighborhood
                    // expanded by observed one-tick motion, never flash position.
                    for(unsigned player=0;player<2;++player) {
                        if(!game->objects().is_active(before_handles[player])
                            || game->objects().generation(before_handles[player])!=before_generations[player]) continue;
                        const auto& ship=game->objects().at(before_handles[player]);
                        const auto& before=before_objects[player];
                        const auto [dx,dy,dz]=pickup_deltas[player];
                        pickup_near[player]|=std::abs(dx)<=60+std::abs(int(ship.world_x)-before.world_x)
                            && std::abs(dy)<=60+std::abs(int(ship.world_y)-before.world_y)
                            && std::abs(dz)<=120+pickup_step_z+std::abs(int(ship.world_z)-before.world_z);
                        std::cerr<<"pickup-contact tick="<<ticks+1<<" player="<<player+1<<" before-delta="<<dx<<','<<dy<<','<<dz
                            <<" item-step-z="<<pickup_step_z<<'\n';
                    }
                    if(!pickup_near[bomb_pickup_player-1] || pickup_near[2-bomb_pickup_player])
                        throw std::runtime_error("Bomb reward without isolated intended collector contact");
                    if(bomb_p2_expect_removed) {
                        if(!bomb_p2_removed || second_player() || byte("LIVESTWO"))
                            throw std::runtime_error("Pickup occurred before native P2 exhaustion and removal");
                        std::cerr<<"pickup-p2-removed lives=0 generation-retired=1 tick="<<ticks+1<<'\n';
                    } else if(bomb_p2_knockouts) {
                        const auto p2=second_player();
                        if(!bomb_p2_dead_seen || bomb_p2_revived || !byte("PTWODEAD")
                            || !game->objects().is_active(p2) || game->objects().at(p2).health)
                            throw std::runtime_error("Knockout pickup did not occur during native P2 death delay");
                        std::cerr<<"pickup-p2-dead health=0 native-dead=1 tick="<<ticks+1<<'\n';
                    }
                    bomb_verified=true;
                    const auto saved=game->save_state();game=game->restored_state(saved);
                    if(game->save_state()!=saved) throw std::runtime_error("Post-pickup state round-trip mismatch");
                    std::cerr<<"bomb-collected player="<<bomb_pickup_player<<" tick="<<ticks+1
                        <<" outcome="<<bomb_outcome
                        <<" counts="<<bombs_before[0]<<','<<bombs_before[1]<<"->"<<bombs_after[0]<<','<<bombs_after[1]
                        <<" state-roundtrip=1\n";
                }
            }
            if(pickup_after_wireframe && !wireframe_phase_done && bomb_verified) {
                wireframe_phase_done=true;bomb_verified=false;
                current_upgrade=upgrade_pickup;pickup_strategy=target_pickup_strategy;
                pickup_before_restored=false;pickup_seen_ahead=false;pickup_position_known={};
                previous_pickup_handle={};previous_pickup_generation=0;
                std::cerr<<"pickup-sequence wireframe=1 next="<<(upgrade_pickup.empty()?"bomb":upgrade_pickup)<<'\n';
            }
            if(bomb_verified && ((laser_progression && current_upgrade=="laser" && laser_collections<3)
                || (wireframe_repeat && current_upgrade=="wireframe" && wireframe_collections<2))) {
                bomb_verified=false;pickup_before_restored=false;pickup_seen_ahead=false;pickup_position_known={};
                previous_pickup_handle={};previous_pickup_generation=0;
            }
            if(trace_map && game->map().cursor()!=previous_map_cursor) {
                previous_map_cursor=game->map().cursor();
                std::cerr<<"map-cursor tick="<<ticks+1<<" mission="<<game->campaign_mission()
                    <<" address="<<std::hex<<previous_map_cursor<<std::dec<<'\n';
            }
            if(game->campaign_active() && game->campaign_clears()==1 && !route_state_checked) {
                const auto saved=game->save_state();
                auto restored=game->restored_state(saved);
                if(restored->save_state()!=saved || restored->campaign_mission()!=game->campaign_mission())
                    throw std::runtime_error("Route state round-trip mismatch");
                auto wrong=*campaign_pack->route;wrong.identity^=1U;
                restored->configure_campaign_route(wrong);
                bool rejected=false;
                try {static_cast<void>(restored->restored_state(saved));}catch(const std::runtime_error&) {rejected=true;}
                if(!rejected) throw std::runtime_error("Mismatched route identity accepted");
                game=game->restored_state(saved);route_state_checked=true;
                std::cerr<<"route-state roundtrip=1 wrong_pack_rejected=1 mission="<<game->campaign_mission()<<'\n';
            }
            if (pause_check) {
                if (was_paused && paused_objects != game->objects().save_state())
                    throw std::runtime_error("Gameplay objects moved during native pause/resume");
                if (game->paused()) {
                    if (!was_paused) paused_objects = game->objects().save_state();
                    pause_started = true; ++paused_ticks;
                }
                else if (was_paused) pause_completed = true;
            }
            previous = held;
            for (unsigned player = 0; player < 2; ++player) {
                const auto handle = before_handles[player];
                if (ticks < 400 || !game->objects().is_active(handle)
                    || game->objects().generation(handle) != before_generations[player]) continue;
                const auto& after = game->objects().at(handle);
                constexpr auto steering = starfox::input::left | starfox::input::right
                    | starfox::input::up | starfox::input::down;
                movement_ticks[player] += (held[player] & steering)
                    && (after.world_x != before_objects[player].world_x
                        || after.world_y != before_objects[player].world_y);
            }
            ++ticks;
            const auto p1 = first_player;
            const auto p2 = second_player();
            const bool active1 = game->objects().is_active(p1);
            const bool active2 = (byte("PLAYERTWOACTIVATED") & 1U)
                && game->objects().is_active(p2);
            if(gate_probe && ticks>=*gate_origin_tick && !gate_probe->gates().complete()) {
                std::array<starfox::simulation::GatePilot,2> samples{};
                const std::array handles{p1,p2};
                if(!game->objects().is_active(p1))throw std::runtime_error("Gate probe lost rail reference ship");
                const auto reference_z=game->objects().at(p1).world_z;
                for(unsigned index=0;index<2;++index) {
                    const auto handle=handles[index];
                    if(!game->objects().is_active(handle) || (index==1 && !active2))continue;
                    const auto& ship=game->objects().at(handle);
                    const auto wrapped=static_cast<std::uint16_t>(int(ship.world_z)-int(reference_z));
                    const auto depth=wrapped<=32767?int(wrapped):int(wrapped)-65536;
                    samples[index]={ship.world_x,ship.world_y,ship.health!=0,game->objects().generation(handle),depth};
                }
                gate_probe->advance(static_cast<std::uint16_t>(reference_z),samples);
                const auto checkpoint=gate_probe->save_state();
                auto restored=make_gate_probe();restored.load_state(checkpoint);
                if(restored.save_state()!=checkpoint)throw std::runtime_error("Gate checkpoint changed during restoration");
                gate_probe=std::move(restored);++gate_checkpoint_roundtrips;
            }
            if(trace_flight) {
                std::cout<<"flight,"<<ticks<<','<<game->scene_revision()<<','<<word("LASTPLAYZ");
                for(const auto handle:std::array{p1,p2}) {
                    const bool active=game->objects().is_active(handle);
                    const auto ship=active?game->objects().at(handle):starfox::simulation::GameObject{};
                    std::cout<<','<<handle<<','<<game->objects().generation(handle)<<','<<active
                        <<','<<ship.world_x<<','<<ship.world_y<<','<<ship.world_z<<','<<unsigned(ship.health);
                }
                std::cout<<','<<unsigned(byte("PLAYERTWOACTIVATED"))
                    <<','<<unsigned(byte("PSHIPFLAGS"))<<','<<unsigned(byte("MAPMODE"))
                    <<','<<unsigned(byte("PLAYERFLYMODE"))<<','<<game->map().cursor()<<'\n';
            }
            both_active_ticks += active1 && active2 && p1 != p2;
            if(authored_shape && authored_mission!=game->campaign_mission()) {
                authored_mission=game->campaign_mission();
                authored_handle={};authored_generation=0;authored_health=0;authored_path=65536;
                authored_seen=false;authored_damage=false;authored_defeated=false;authored_state_checked=false;
                authored_meter_max=0;
                std::cerr<<"authored-mission reset="<<authored_mission<<" tick="<<ticks<<'\n';
            }
            const auto meter = game->peek_meter_state();
            if(component_shapes[0]) {
                if(component_group_complete) {
                    bool next_group=false;
                    for(const auto handle:game->objects().active_handles()) {
                        const auto& object=game->objects().at(handle);
                        if(!object.health || object.health==255
                            || (object.shape!=component_shapes[0] && object.shape!=component_shapes[1])) continue;
                        bool previous_actor=false;
                        for(const auto& check:component_checks)
                            previous_actor|=handle==check.handle && game->objects().generation(handle)==check.generation;
                        next_group|=!previous_actor;
                    }
                    if(next_group) {
                        component_checks={};component_meter_max=0;component_group_complete=false;
                    }
                }
                const auto signals=word("MAPVAR4");
                unsigned total_health{};bool both_seen=true,all_dead=true,missing=false,defeated_removed=false;
                for(unsigned slot=0;slot<2;++slot) {
                    auto& check=component_checks[slot];
                    if(!check.seen) for(const auto handle:game->objects().active_handles()) {
                        const auto& object=game->objects().at(handle);
                        if(object.shape!=component_shapes[slot] || !object.health || object.health==255) continue;
                        if(component_shapes[0]==component_shapes[1] && (object.world_x<0)!=(slot==0)) continue;
                        check.seen=true;check.handle=handle;check.generation=game->objects().generation(handle);check.health=object.health;break;
                    }
                    const bool active=check.seen && game->objects().is_active(check.handle)
                        && game->objects().generation(check.handle)==check.generation;
                    if(active) {
                        const auto hp=game->objects().at(check.handle).health;
                        check.damaged|=hp<check.health;
                        if(hp!=check.health) std::cerr<<"boss-component slot="<<slot<<" tick="<<ticks<<" hp="<<unsigned(hp)<<'\n';
                        check.health=hp;
                    }
                    check.defeated|=check.seen && check.damaged && check.health==0 && ((signals>>(8*slot))&255U)==1U;
                    defeated_removed|=check.defeated && !active;
                    both_seen&=check.seen;all_dead&=check.defeated;
                    missing|=check.seen && !active && !check.defeated;
                    total_health+=active?check.health:0U;
                }
                if(both_seen) {
                    if(!component_meter_max && meter.boss_max_health) component_meter_max=meter.boss_max_health;
                    if(meter.boss_health!=(all_dead || missing?0U:total_health)
                        || meter.boss_max_health!=(all_dead || missing?0U:component_meter_max))
                        throw std::runtime_error("Aggregate component meter disagrees with native actor health");
                    ++component_meter_checks;
                }
                boss_seen|=both_seen;boss_health_dropped|=component_checks[0].damaged || component_checks[1].damaged;
                boss_defeated|=all_dead;
                if(all_dead && !component_group_complete) {
                    component_group_complete=true;++completed_component_groups;
                    std::cerr<<"boss-component-group completed="<<completed_component_groups<<" tick="<<ticks<<'\n';
                }
                if(!component_state_checked && defeated_removed && component_checks[0].defeated!=component_checks[1].defeated && total_health>0) {
                    const auto saved=game->save_state();auto restored=game->restored_state(saved);
                    if(restored->save_state()!=saved) throw std::runtime_error("Component boss state round-trip mismatch");
                    game=std::move(restored);component_state_checked=true;
                    std::cerr<<"boss-components state-roundtrip=1 removed-component=1 tick="<<ticks<<" maximum="<<component_meter_max<<'\n';
                }
            }
            if(authored_shape) {
                if(!authored_seen) for(const auto handle:game->objects().active_handles()) {
                    const auto& object=game->objects().at(handle);
                    if(object.shape!=authored_shape || !object.health || object.health==255) continue;
                    authored_seen=true;authored_handle=handle;authored_generation=game->objects().generation(handle);
                    authored_health=object.health;break;
                }
                if(authored_seen && game->objects().is_active(authored_handle)
                    && game->objects().generation(authored_handle)==authored_generation) {
                    const auto& object=game->objects().at(authored_handle);
                    if(campaign_pack->route->authored_boss_meter) {
                        if(object.health) {
                            if(!authored_meter_max) authored_meter_max=meter.boss_max_health;
                            if(!authored_meter_max || meter.boss_max_health!=authored_meter_max
                                || meter.boss_health!=object.health || object.health>authored_meter_max)
                                throw std::runtime_error("Authored boss meter differs from living actor health");
                        } else if(meter.boss_health || meter.boss_max_health)
                            throw std::runtime_error("Authored boss meter survived lethal damage");
                        ++authored_meter_checks;
                    }
                    const auto path=static_cast<std::uint16_t>(object.scratch_words[1]);
                    authored_damage|=object.health<authored_health;
                    if(path!=authored_path || object.health!=authored_health)
                        std::cerr<<"authored-boss tick="<<ticks<<" hp="<<unsigned(object.health)
                            <<" path="<<std::hex<<path<<std::dec<<" signal="<<unsigned(byte("MAPVAR4"))<<'\n';
                    authored_path=path;authored_health=object.health;
                }
                authored_defeated|=authored_seen && authored_damage && byte("MAPVAR4")==1;
                boss_seen|=authored_seen;boss_health_dropped|=authored_damage;boss_defeated|=authored_defeated;
                if(authored_damage && authored_health>0 && authored_health<=80 && !authored_state_checked) {
                    const auto saved=game->save_state();
                    auto restored=game->restored_state(saved);
                    if(restored->save_state()!=saved) throw std::runtime_error("Authored boss state round-trip mismatch");
                    game=std::move(restored);authored_state_checked=true;
                    std::cerr<<"authored-boss state-roundtrip=1 tick="<<ticks<<'\n';
                }
            }
            both_alive_ticks += active1 && active2 && p1 != p2
                && !meter.player_one_dead && game->objects().at(p2).health > 0;
            independent_input_ticks += active1 && active2 && p1 != p2 && held[0] != held[1];
            if (!observing_custom && boss_seen && previous_boss_health > 0 && meter.boss_health == 0) boss_defeated = true;
            if (!observing_custom && meter.boss_max_health && meter.boss_health) boss_seen = true;
            if (!observing_custom && boss_seen && previous_boss_health > meter.boss_health) boss_health_dropped = true;
            if (meter.boss_max_health && (!boss_seen || ticks % 500 == 0)) {
                std::cerr << "boss_objects tick=" << ticks << '\n';
                for (const auto handle : game->objects().active_handles()) {
                    const auto& object = game->objects().at(handle);
                    if (!object.health) continue;
                    std::cerr << handle << " xyz=" << object.world_x << ',' << object.world_y << ','
                        << object.world_z << " hp=" << unsigned(object.health) << " strategy="
                        << std::hex << object.strategy_address << std::dec;
                    for (const auto& [name, addresses] : symbols.entries())
                        if (std::find(addresses.begin(), addresses.end(), object.strategy_address) != addresses.end())
                            std::cerr << ' ' << name;
                    std::cerr << '\n';
                }
            }
            if(game->campaign_active()) {
                auto& check=mission_checks.at(game->campaign_mission());
                check.alive+=active1 && active2 && !meter.player_one_dead && game->objects().at(p2).health>0;
                check.independent+=active1 && active2 && held[0]!=held[1];
                check.boss|=meter.boss_max_health && meter.boss_health;
                check.boss|=authored_seen;
                check.defeated|=authored_defeated;
                check.authored_state|=authored_state_checked;
                if(component_shapes[0]) {
                    check.boss|=component_checks[0].seen && component_checks[1].seen;
                    check.defeated|=component_checks[0].defeated && component_checks[1].defeated;
                }
                check.defeated|=!observing_custom && check.boss && previous_boss_health>0 && meter.boss_health==0;
                check.results|=game->stage_results_state().active;
            }
            previous_boss_health = meter.boss_health;
            results_seen = results_seen || game->stage_results_state().active;
            if (ticks % 100 == 0 || ticks == 1 || ticks == 320 || ticks == 360) {
                const auto obj1 = active1 ? game->objects().at(p1) : starfox::simulation::GameObject{};
                const auto obj2 = active2 ? game->objects().at(p2) : starfox::simulation::GameObject{};
                std::cout << ticks << ',' << unsigned(game->flow_state()) << ',' << p1 << ','
                    << obj1.world_x << ',' << obj1.world_y << ',' << (active2 ? p2 : 0) << ','
                    << obj2.world_x << ',' << obj2.world_y << ',' << unsigned(obj2.health) << ','
                    << unsigned(byte("LIVES")) << ','
                    << unsigned(byte("LIVESTWO")) << ','
                    << unsigned(meter.boss_health) << ',' << unsigned(meter.boss_max_health) << ','
                    << word("LEVELFINISHED") << ','
                    << game->map().cursor() << ',' << std::hex << state_checksum()
                    << std::dec << '\n' << std::flush;
            }
            if ((game->campaign_active()?game->campaign_complete():results_seen) || game->flow_state() == starfox::simulation::GameFlowState::game_over) break;
        }
        if ((game->campaign_active()?game->campaign_complete():results_seen) || game->flow_state() == starfox::simulation::GameFlowState::game_over) break;
    }
    std::cout << "observation ticks=" << ticks << " both_active_ticks=" << both_active_ticks
        << " both_alive_ticks=" << both_alive_ticks
        << " boss_seen=" << boss_seen << " boss_health_dropped=" << boss_health_dropped
        << " boss_defeated=" << boss_defeated
        << " independent_input_ticks=" << independent_input_ticks
        << " p1_movement_ticks=" << movement_ticks[0] << " p2_movement_ticks=" << movement_ticks[1]
        << " campaign_clears=" << game->campaign_clears() << " campaign_complete=" << game->campaign_complete()
        << " stage_results=" << results_seen << " state_checksum=" << std::hex
        << state_checksum() << std::dec << '\n';
    // Default mode remains observational. --require-clear additionally checks
    // independent controls/movement, living players, boss defeat and a native
    // clear. Authored routes may end through a special fade without a tally.
    if (recording.is_open()) {
        recording.flush();
        if (!recording) throw std::runtime_error("Input recording write failed");
    }
    if (!replay_path.empty() && ticks != replay.size())
        throw std::runtime_error("Replay length differs from the recorded clear");
    if (pause_check) {
        std::cerr << "pause-check paused_ticks=" << paused_ticks << " resumed=" << pause_completed << '\n';
        if (!pause_completed || paused_ticks < 100) return 1;
    }
    if(require_clear && bomb_pickup_player && bomb_outcome!="absent" && !bomb_verified)
        throw std::runtime_error(upgrade_pickup.empty()?"Expected bomb outcome was not observed: "+bomb_outcome
            :"Expected native upgrade collection was not observed: "+upgrade_pickup);
    if(require_clear && wireframe_repeat && wireframe_collections!=2)
        throw std::runtime_error("Both wireframe pickups must collect while retaining both shields");
    if(require_clear && laser_progression && (laser_collections!=3 || laser_fire_checks!=6))
        throw std::runtime_error("Laser progression did not verify all three collections and both players' firing tiers");
    if(require_clear && laser_wing_fault_tick && (!wing_fault_injected || !wing_broken_seen || !wing_upgrade_lost || !wing_repair_started || !wing_repaired))
        throw std::runtime_error("Native wing break, repair pickup and full recovery were not all observed");
    if(require_clear && !bomb_p2_knockout_ticks.empty()
        && (bomb_p2_knockouts!=bomb_p2_knockout_ticks.size() || bomb_p2_deaths!=bomb_p2_knockouts
            || (bomb_p2_expect_removed?(!bomb_p2_removed || bomb_p2_revivals+1!=bomb_p2_knockouts)
                :bomb_p2_revivals!=bomb_p2_knockouts)))
        throw std::runtime_error("Expected native P2 death/revival/removal sequence was not observed");
    if(require_clear && check_wireframe_shields && wireframe_shield_checks!=2)
        throw std::runtime_error("Both native shield contact branches must pass");
    if(game->campaign_active()) {
        if(component_shapes[0]) {
            std::cerr<<"component-meter checks="<<component_meter_checks<<" maximum="<<component_meter_max
                <<" defeated="<<component_checks[0].defeated<<','<<component_checks[1].defeated
                <<" groups="<<completed_component_groups<<" expected="<<expected_component_groups<<'\n';
            if(require_clear && (!component_meter_checks || !component_meter_max || !component_state_checked
                || completed_component_groups!=expected_component_groups)) return 1;
        }
        if(authored_shape && campaign_pack->route->authored_boss_meter) {
            std::cerr<<"authored-meter checks="<<authored_meter_checks<<" maximum="<<authored_meter_max<<'\n';
            if(require_clear && !authored_meter_checks) return 1;
        }
        for(std::size_t i=0;i<mission_checks.size();++i) {
            const auto& check=mission_checks[i];
            std::cerr<<"route-mission index="<<i<<" alive="<<check.alive<<" independent="<<check.independent
                <<" boss="<<check.boss<<" defeated="<<check.defeated<<" results="<<check.results
                <<" authored_state="<<check.authored_state<<'\n';
            if((check.results || check.boss || check.alive) && (!check.alive || !check.independent || !check.defeated
                || (authored_shape && !check.authored_state))) return 1;
        }
        if(require_clear && (!route_state_checked || !game->campaign_complete())) return 1;
    }
    if(gate_probe) {
        const auto& progress=gate_probe->gates().state();
        std::cerr<<"flight-gates origin="<<*gate_origin_tick<<" distance="<<progress.distance
            <<" cleared="<<progress.cleared<<" failed="<<progress.failed<<" owners=";
        for(unsigned n=0;n<7;++n)std::cerr<<unsigned(progress.cleared_by[n]);
        std::cerr<<" checkpoint_roundtrips="<<gate_checkpoint_roundtrips<<'\n';
        if(!gate_probe->gates().complete() || !gate_checkpoint_roundtrips)return 1;
        unsigned contributors{};
        for(unsigned n=0;n<7;++n)contributors|=progress.cleared_by[n];
        if(contributors!=3)return 1;
    }
    if (require_clear) return both_alive_ticks && independent_input_ticks
        && movement_ticks[0] && movement_ticks[1] && boss_defeated
        && (!authored_shape || authored_state_checked)
        && (game->campaign_active()?game->campaign_complete():results_seen) ? 0 : 1;
    return both_active_ticks ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << "EX co-op check: " << error.what() << '\n';
    return 1;
}
