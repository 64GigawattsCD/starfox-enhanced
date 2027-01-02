enable_language(C)
get_filename_component(STARFOX_SF2_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(SF2_SOURCE "${STARFOX_SF2_ROOT}/third_party/arwing2/src")
add_library(starfox_sf2_core STATIC
    "${SF2_SOURCE}/cpu.c" "${STARFOX_SF2_ROOT}/src/sf2/mem_host.c" "${SF2_SOURCE}/ppu.c"
    "${STARFOX_SF2_ROOT}/src/sf2/apu_host.c" "${SF2_SOURCE}/gsu.c" "${SF2_SOURCE}/hd.c"
    "${SF2_SOURCE}/smooth.c" "${SF2_SOURCE}/recomp_rt.c"
    "${STARFOX_SF2_ROOT}/src/sf2/interpreter_tables.c")
target_include_directories(starfox_sf2_core PUBLIC "${SF2_SOURCE}")
target_compile_features(starfox_sf2_core PRIVATE c_std_11)
if(MSVC)
    target_compile_definitions(starfox_sf2_core PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
set_target_properties(starfox_sf2_core PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
add_library(starfox_sf2_runtime SHARED "${STARFOX_SF2_ROOT}/src/sf2/session.c")
target_link_libraries(starfox_sf2_runtime PRIVATE starfox_sf2_core)
target_include_directories(starfox_sf2_runtime PUBLIC "${STARFOX_SF2_ROOT}/include")
target_compile_definitions(starfox_sf2_runtime PRIVATE STARFOX_SF2_BUILD)
set_target_properties(starfox_sf2_runtime PROPERTIES C_VISIBILITY_PRESET hidden)
if(NOT MSVC)
    target_link_libraries(starfox_sf2_runtime PRIVATE m)
endif()
