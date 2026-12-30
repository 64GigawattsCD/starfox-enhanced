#include "starfox/input/buttons.hpp"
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

// Headless observation of the real EX strategies. Reads the user's existing
// companion in memory; creates no ROM, audio device, window or save file.
int main(int argc, char** argv) try {
    if (argc < 2 || argc > 5) {
        std::cerr << "usage: starfox_ex_coop_check ASSETS.BIN [map] [ticks] [fps]\n";
        return 2;
    }
    std::ifstream file(argv[1], std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open the local asset companion");
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    if (bytes.size() < 12) throw std::runtime_error("Truncated asset companion");
    const auto manifest = std::uint32_t(bytes[8]) | (std::uint32_t(bytes[9]) << 8)
        | (std::uint32_t(bytes[10]) << 16) | (std::uint32_t(bytes[11]) << 24);
    auto bundle = starfox::assets::decode_runtime_bundle(bytes, manifest);
    const starfox::assets::RomImage rom{std::move(bundle.starfox_ex_rom)};
    const auto symbols = starfox::assets::SymbolMap::parse(bundle.starfox_ex_symbols);
    const auto address = [&](const char* name) {
        const auto& matches = symbols.find(name);
        if (matches.empty()) throw std::runtime_error(std::string("Missing symbol: ") + name);
        return matches.front();
    };
    const std::string map = argc > 2 ? argv[2] : "LEVEL1_1";
    const auto max_ticks = argc > 3 ? std::stoul(argv[3]) : 6000UL;
    const auto fps = argc > 4 ? std::stoul(argv[4]) : 60UL;
    if (!fps || fps > 480 || max_ticks > 100000) throw std::runtime_error("Invalid run limits");
    auto game = std::make_unique<starfox::simulation::GameSimulation>(
        rom, symbols, map, std::span<const std::uint8_t>{}, true);
    game->set_experience(starfox::simulation::Experience::starfox_ex);
    game->set_timing_mode(starfox::simulation::TimingMode::unlocked_20_fps);
    game->set_presentation_fps(static_cast<std::uint16_t>(fps));
    // Select the native two-human mode, not the one-controller mirrored mode
    // or the CPU wingman. The source strategy performs the actual spawn.
    game->map().write_native_byte(address("NUMPLAYERS"), 2);
    game->map().write_native_byte(address("MULTITAPMODE"), 0);
    game->map().write_native_byte(address("PLAYERTWOCPUACTIVATED"), 0);
    game->map().write_native_byte(address("PLAYERTWOREADY"), 2);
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
    std::array<starfox::input::ButtonMask, 2> previous{};
    const auto first_player = game->player();
    const std::array<std::array<const char*, 4>, 2> target_names{{
        {"BOSS7HATCH_STRAT", "BOSS7LAUNCHERT_STRAT", "BOSS7LAUNCHERB_STRAT", "BOSS7C_STRAT"},
        {"BOSS7LAUNCHERT_STRAT", "BOSS7LAUNCHERB_STRAT", "BOSS7HATCH_STRAT", "BOSS7C_STRAT"}}};
    std::array<std::array<std::uint32_t, 4>, 2> target_strategies{};
    for (unsigned player = 0; player < 2; ++player)
        for (unsigned part = 0; part < 4; ++part)
            target_strategies[player][part] = address(target_names[player][part]);
    unsigned long ticks{};
    unsigned long both_active_ticks{};
    bool boss_seen{}, boss_health_dropped{}, results_seen{};
    unsigned previous_boss_health{};
    std::cout << "tick,flow,p1,p1x,p1y,p2,p2x,p2y,p2hp,lives1,lives2,boss,maxboss,level_finished,map_cursor,state_checksum\n";
    const auto state_checksum = [&] {
        // Non-cryptographic replay checksum over canonical serialization,
        // excluding presentation settings. Never hash padded C++ structs.
        std::uint64_t checksum = 14695981039346656037ULL;
        for (const auto& state : {game->objects().save_state(), game->map().save_state()})
            for (const auto byte : state) checksum = (checksum ^ byte) * 1099511628211ULL;
        return checksum;
    };
    for (unsigned long frame = 0; ticks < max_ticks && frame < max_ticks * fps; ++frame) {
        const auto batch = clock.advance(static_cast<std::uint32_t>(fps));
        for (unsigned phase = 0; phase < batch.video_phases && ticks < max_ticks; ++phase) {
            game->present_frame();
            if (!game->logic_tick_ready()) continue;
            std::array<starfox::input::ButtonMask, 2> held{};
            if (ticks > 200) {
                if (ticks % 6 != 5) held.fill(starfox::input::y);
                // Deliberately different movement proves routing reaches ships.
                if (ticks >= 300 && ticks < 320) held[0] |= starfox::input::left;
                if (ticks >= 300 && ticks < 320) held[1] |= starfox::input::right;
                if (ticks >= 340 && ticks < 360) held[0] |= starfox::input::right;
                if (ticks >= 340 && ticks < 360) held[1] |= starfox::input::left;
            }
            if (ticks >= 400) {
                const std::array handles{first_player, object_handle(word("PLAYPTTWO"))};
                for (unsigned player = 0; player < 2; ++player) {
                    if (!game->objects().is_active(handles[player])) continue;
                    const auto& ship = game->objects().at(handles[player]);
                    int target_x = player ? 60 : -60;
                    int target_y = -300;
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
                    if (found_target) {
                        // Native world X increases toward screen-left. Aim using
                        // ship angles, since distant weak points lie outside the
                        // player's movement box. Input changes both aim and position.
                        const int dz = static_cast<std::int16_t>(target_z - ship.world_z);
                        if (dz > 0) {
                            constexpr double angle_units = 256.0 / (2.0 * 3.141592653589793);
                            const double yaw = std::atan2(double(target_x - ship.world_x), double(dz)) * angle_units;
                            const double pitch = std::atan2(double(target_y - ship.world_y), double(dz)) * angle_units;
                            const int current_yaw = static_cast<std::int8_t>(ship.rotation_y);
                            const int current_pitch = static_cast<std::int8_t>(ship.rotation_x);
                            if (current_yaw < yaw - 0.5) held[player] |= starfox::input::left;
                            if (current_yaw > yaw + 0.5) held[player] |= starfox::input::right;
                            if (current_pitch < pitch - 0.5) held[player] |= starfox::input::up;
                            if (current_pitch > pitch + 0.5) held[player] |= starfox::input::down;
                        }
                    } else {
                        if (ship.world_x < target_x - 12) held[player] |= starfox::input::left;
                        if (ship.world_x > target_x + 12) held[player] |= starfox::input::right;
                        if (ship.world_y < target_y - 12) held[player] |= starfox::input::up;
                        if (ship.world_y > target_y + 12) held[player] |= starfox::input::down;
                    }
                }
            }
            const auto input = [&](unsigned player) {
                return starfox::input::TickInput{held[player],
                    static_cast<starfox::input::ButtonMask>(held[player] & ~previous[player]),
                    static_cast<starfox::input::ButtonMask>(previous[player] & ~held[player])};
            };
            const std::array secondary{input(1)};
            game->set_secondary_inputs(secondary);
            static_cast<void>(game->tick(input(0)));
            previous = held;
            ++ticks;
            const auto p1 = first_player;
            const auto p2 = object_handle(word("PLAYPTTWO"));
            const bool active1 = game->objects().is_active(p1);
            const bool active2 = (byte("PLAYERTWOACTIVATED") & 1U)
                && game->objects().is_active(p2);
            both_active_ticks += active1 && active2 && p1 != p2;
            const auto meter = game->peek_meter_state();
            if (meter.boss_max_health && meter.boss_health) boss_seen = true;
            if (boss_seen && previous_boss_health > meter.boss_health) boss_health_dropped = true;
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
            if (results_seen || game->flow_state() == starfox::simulation::GameFlowState::game_over) break;
        }
        if (results_seen || game->flow_state() == starfox::simulation::GameFlowState::game_over) break;
    }
    std::cout << "observation ticks=" << ticks << " both_active_ticks=" << both_active_ticks
        << " boss_seen=" << boss_seen << " boss_health_dropped=" << boss_health_dropped
        << " stage_results=" << results_seen << " state_checksum=" << std::hex
        << state_checksum() << std::dec << '\n';
    // This is an audit probe, not yet a stage-clear acceptance test. Failure to
    // instantiate two independently represented players is an explicit failure.
    return both_active_ticks ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << "EX co-op check: " << error.what() << '\n';
    return 1;
}
