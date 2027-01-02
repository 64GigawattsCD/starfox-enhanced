cmake_minimum_required(VERSION 3.22)
project(starfox_fork_baseline LANGUAGES CXX)
enable_testing()
find_package(Threads REQUIRED)
get_filename_component(STARFOX_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

add_executable(starfox_fork_all_range_tests
    "${STARFOX_ROOT}/tests/all_range_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/timing/fixed_step.cpp")
target_include_directories(starfox_fork_all_range_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_all_range_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_all_range_tests COMMAND starfox_fork_all_range_tests)

add_executable(starfox_fork_arena_combat_tests
    "${STARFOX_ROOT}/tests/arena_combat_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_combat.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/timing/fixed_step.cpp")
target_include_directories(starfox_fork_arena_combat_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_arena_combat_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_arena_combat_tests COMMAND starfox_fork_arena_combat_tests)

add_executable(starfox_fork_arena_save_tests
    "${STARFOX_ROOT}/tests/arena_save_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_save.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_combat.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp")
target_include_directories(starfox_fork_arena_save_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_arena_save_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_arena_save_tests COMMAND starfox_fork_arena_save_tests)

add_executable(starfox_fork_all_range_view_tests
    "${STARFOX_ROOT}/src/simulation/arena_combat.cpp"
    "${STARFOX_ROOT}/tests/all_range_view_tests.cpp"
    "${STARFOX_ROOT}/src/render/arena_presentation.cpp"
    "${STARFOX_ROOT}/src/render/all_range_view.cpp"
    "${STARFOX_ROOT}/src/render/arena_interior.cpp"
    "${STARFOX_ROOT}/src/render/arena_terrain.cpp"
    "${STARFOX_ROOT}/src/render/walker_model.cpp"
    "${STARFOX_ROOT}/src/render/software_renderer.cpp"
    "${STARFOX_ROOT}/src/render/face_material.cpp"
    "${STARFOX_ROOT}/src/render/framebuffer.cpp"
    "${STARFOX_ROOT}/src/render/palette.cpp"
    "${STARFOX_ROOT}/src/render/row_workers.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/assets/runtime_bundle.cpp"
    "${STARFOX_ROOT}/src/assets/bps.cpp"
    "${STARFOX_ROOT}/src/assets/shape_decoder.cpp")
target_include_directories(starfox_fork_all_range_view_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_all_range_view_tests PRIVATE cxx_std_20)
target_link_libraries(starfox_fork_all_range_view_tests PRIVATE Threads::Threads)
add_test(NAME starfox_fork_all_range_view_tests COMMAND starfox_fork_all_range_view_tests)

# Exercise the real upstream timing/input/interpolation tests without SDL,
# cartridge data, generated shaders, downloads, or a complete game build.
add_executable(starfox_fork_timing_tests
    "${STARFOX_ROOT}/tests/timing_tests.cpp"
    "${STARFOX_ROOT}/src/timing/fixed_step.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/render/presentation_history.cpp")
target_include_directories(starfox_fork_timing_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_timing_tests PRIVATE cxx_std_20)
target_link_libraries(starfox_fork_timing_tests PRIVATE Threads::Threads)
add_test(NAME starfox_fork_timing_tests COMMAND starfox_fork_timing_tests)

foreach(check IN ITEMS bit_cast_compat irq_palette coop_replay)
    add_executable(starfox_fork_${check}_tests "${STARFOX_ROOT}/tests/${check}_tests.cpp")
    target_include_directories(starfox_fork_${check}_tests PRIVATE "${STARFOX_ROOT}/include")
    target_compile_features(starfox_fork_${check}_tests PRIVATE cxx_std_20)
    add_test(NAME starfox_fork_${check}_tests COMMAND starfox_fork_${check}_tests)
endforeach()
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_definitions(starfox_fork_bit_cast_compat_tests PRIVATE STARFOX_FORCE_BIT_CAST_BUILTIN=1)
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME starfox_fork_dockable_mech_generated COMMAND "${Python3_EXECUTABLE}" "${STARFOX_ROOT}/tools/generate_dockable_mech.py" --check)
add_executable(starfox_fork_arena_touch_tests "${STARFOX_ROOT}/tests/arena_touch_tests.cpp")
target_include_directories(starfox_fork_arena_touch_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_arena_touch_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_arena_touch_tests COMMAND starfox_fork_arena_touch_tests)
add_executable(starfox_fork_speech_cache_tests
    "${STARFOX_ROOT}/tests/speech_cache_tests.cpp"
    "${STARFOX_ROOT}/src/assets/bps.cpp")
target_include_directories(starfox_fork_speech_cache_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_speech_cache_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_speech_cache_tests COMMAND starfox_fork_speech_cache_tests)
foreach(check IN ITEMS campaign_project campaign_native campaign_editor campaign_paths campaign_program campaign_mission campaign_dialogue campaign_speech campaign_route campaign_variation interception_project interception_editor)
    add_test(NAME starfox_fork_${check}_tests
        COMMAND "${Python3_EXECUTABLE}" "${STARFOX_ROOT}/tests/${check}_tests.py")
endforeach()

add_executable(starfox_fork_campaign_pack_tests
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp"
    "${STARFOX_ROOT}/tests/campaign_pack_tests.cpp"
    "${STARFOX_ROOT}/src/assets/bps.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp")
target_include_directories(starfox_fork_campaign_pack_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_campaign_pack_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_campaign_pack_tests COMMAND starfox_fork_campaign_pack_tests)

add_executable(starfox_fork_campaign_dialogue_renderer_tests
    "${STARFOX_ROOT}/tests/campaign_dialogue_renderer_tests.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/render/scaled_text_renderer.cpp"
    "${STARFOX_ROOT}/src/render/framebuffer.cpp"
    "${STARFOX_ROOT}/src/render/palette.cpp"
    "${STARFOX_ROOT}/src/render/row_workers.cpp")
target_include_directories(starfox_fork_campaign_dialogue_renderer_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_campaign_dialogue_renderer_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_campaign_dialogue_renderer_tests COMMAND starfox_fork_campaign_dialogue_renderer_tests)

target_link_libraries(starfox_fork_campaign_dialogue_renderer_tests PRIVATE Threads::Threads)

add_executable(starfox_fork_campaign_library_tests
    "${STARFOX_ROOT}/src/simulation/interception.cpp"
    "${STARFOX_ROOT}/src/simulation/interception_session.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_combat.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp"
    "${STARFOX_ROOT}/tests/campaign_library_tests.cpp"
    "${STARFOX_ROOT}/src/assets/bps.cpp")
target_include_directories(starfox_fork_campaign_library_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_campaign_library_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_campaign_library_tests COMMAND starfox_fork_campaign_library_tests)

add_executable(starfox_fork_arena_interior_tests
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp"
    "${STARFOX_ROOT}/tests/arena_interior_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp")
target_include_directories(starfox_fork_arena_interior_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_arena_interior_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_arena_interior_tests COMMAND starfox_fork_arena_interior_tests)

add_executable(starfox_fork_interception_tests
    "${STARFOX_ROOT}/src/simulation/interception.cpp"
    "${STARFOX_ROOT}/tests/interception_tests.cpp")
target_include_directories(starfox_fork_interception_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_interception_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_interception_tests COMMAND starfox_fork_interception_tests)

add_executable(starfox_fork_interception_session_tests
    "${STARFOX_ROOT}/src/simulation/interception.cpp"
    "${STARFOX_ROOT}/src/simulation/interception_session.cpp"
    "${STARFOX_ROOT}/src/simulation/interception_save.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_save.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_combat.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/tests/interception_session_tests.cpp"
    "${STARFOX_ROOT}/tests/interception_save_tests.cpp")
target_include_directories(starfox_fork_interception_session_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_interception_session_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_interception_session_tests COMMAND starfox_fork_interception_session_tests)

add_executable(starfox_fork_flight_gates_tests "${STARFOX_ROOT}/tests/flight_gates_tests.cpp")
target_include_directories(starfox_fork_flight_gates_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_flight_gates_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_flight_gates_tests COMMAND starfox_fork_flight_gates_tests)

add_executable(starfox_fork_dockable_vehicles_tests "${STARFOX_ROOT}/tests/dockable_vehicles_tests.cpp")
target_include_directories(starfox_fork_dockable_vehicles_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_dockable_vehicles_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_dockable_vehicles_tests COMMAND starfox_fork_dockable_vehicles_tests)

add_executable(starfox_fork_dockable_world_tests
    "${STARFOX_ROOT}/tests/dockable_world_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp")
target_include_directories(starfox_fork_dockable_world_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_dockable_world_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_dockable_world_tests COMMAND starfox_fork_dockable_world_tests)

add_executable(starfox_fork_dockable_mech_tests
    "${STARFOX_ROOT}/tests/dockable_mech_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp")
target_include_directories(starfox_fork_dockable_mech_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_dockable_mech_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_dockable_mech_tests COMMAND starfox_fork_dockable_mech_tests)

add_executable(starfox_fork_dockable_combat_tests
    "${STARFOX_ROOT}/tests/dockable_combat_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_combat.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_save.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp")
target_include_directories(starfox_fork_dockable_combat_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_dockable_combat_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_dockable_combat_tests COMMAND starfox_fork_dockable_combat_tests)

add_executable(starfox_fork_dockable_tank_tests
    "${STARFOX_ROOT}/tests/dockable_tank_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp")
target_include_directories(starfox_fork_dockable_tank_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_dockable_tank_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_dockable_tank_tests COMMAND starfox_fork_dockable_tank_tests)

add_executable(starfox_fork_dockable_ground_tests
    "${STARFOX_ROOT}/tests/dockable_ground_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp")
target_include_directories(starfox_fork_dockable_ground_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_dockable_ground_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_dockable_ground_tests COMMAND starfox_fork_dockable_ground_tests)

add_executable(starfox_fork_dockable_ground_combat_tests
    "${STARFOX_ROOT}/src/render/arena_presentation.cpp"
    "${STARFOX_ROOT}/tests/dockable_ground_combat_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_combat.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_save.cpp"
    "${STARFOX_ROOT}/src/simulation/all_range.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp")
target_include_directories(starfox_fork_dockable_ground_combat_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_dockable_ground_combat_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_dockable_ground_combat_tests COMMAND starfox_fork_dockable_ground_combat_tests)

add_executable(starfox_fork_water_transfer_tests
    "${STARFOX_ROOT}/tests/water_transfer_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp")
target_include_directories(starfox_fork_water_transfer_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_water_transfer_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_water_transfer_tests COMMAND starfox_fork_water_transfer_tests)

add_executable(starfox_fork_submarine_transfer_tests
    "${STARFOX_ROOT}/tests/submarine_transfer_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp")
target_include_directories(starfox_fork_submarine_transfer_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_submarine_transfer_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_submarine_transfer_tests COMMAND starfox_fork_submarine_transfer_tests)

add_executable(starfox_fork_submarine_motion_tests
    "${STARFOX_ROOT}/tests/submarine_motion_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp")
target_include_directories(starfox_fork_submarine_motion_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_submarine_motion_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_submarine_motion_tests COMMAND starfox_fork_submarine_motion_tests)

add_executable(starfox_fork_submarine_fleet_tests
    "${STARFOX_ROOT}/tests/submarine_fleet_tests.cpp"
    "${STARFOX_ROOT}/src/simulation/math.cpp"
    "${STARFOX_ROOT}/src/assets/rom.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_interior.cpp"
    "${STARFOX_ROOT}/src/simulation/arena_terrain.cpp")
target_include_directories(starfox_fork_submarine_fleet_tests PRIVATE "${STARFOX_ROOT}/include")
target_compile_features(starfox_fork_submarine_fleet_tests PRIVATE cxx_std_20)
add_test(NAME starfox_fork_submarine_fleet_tests COMMAND starfox_fork_submarine_fleet_tests)
