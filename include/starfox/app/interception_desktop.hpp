#pragma once
#include <filesystem>
namespace starfox::app {
int run_interception_desktop(int argc,char** argv);
int run_interception_library(const std::filesystem::path& assets,const std::filesystem::path& scenario,const std::filesystem::path& data,bool resume,unsigned touch_players=0);
}
