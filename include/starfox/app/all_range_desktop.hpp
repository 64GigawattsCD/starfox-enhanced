#pragma once
namespace starfox::app {
// Explicit experimental mode; owns its SDL lifetime and never opens game saves.
int run_all_range_desktop(int argc, char** argv);
}
