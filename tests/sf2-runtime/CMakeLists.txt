cmake_minimum_required(VERSION 3.22)
project(starfox_sf2_runtime_probe LANGUAGES C)
get_filename_component(STARFOX_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(SF2_SOURCE "${STARFOX_ROOT}/third_party/arwing2/src")
add_library(starfox_sf2_runtime STATIC
    "${SF2_SOURCE}/cpu.c" "${SF2_SOURCE}/mem.c" "${SF2_SOURCE}/ppu.c"
    "${SF2_SOURCE}/apu.c" "${SF2_SOURCE}/gsu.c" "${SF2_SOURCE}/hd.c"
    "${SF2_SOURCE}/smooth.c" "${SF2_SOURCE}/recomp_rt.c"
    "${STARFOX_ROOT}/src/sf2/interpreter_tables.c")
target_include_directories(starfox_sf2_runtime PUBLIC "${SF2_SOURCE}")
target_compile_features(starfox_sf2_runtime PRIVATE c_std_11)
if(MSVC)
    target_compile_definitions(starfox_sf2_runtime PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_executable(starfox_sf2_runtime_check "${STARFOX_ROOT}/tools/check_sf2_runtime.c")
target_link_libraries(starfox_sf2_runtime_check PRIVATE starfox_sf2_runtime)
if(MSVC)
    target_compile_definitions(starfox_sf2_runtime_check PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_link_libraries(starfox_sf2_runtime_check PRIVATE m)
endif()
