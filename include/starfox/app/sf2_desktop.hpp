#pragma once
#include <filesystem>
namespace starfox::app {
// SDL is owned by the caller. True returns to the library; false quits.
bool run_sf2_desktop(const std::filesystem::path& rom,const std::filesystem::path& data);
std::filesystem::path configured_sf2_rom(const std::filesystem::path& data_root);
}
