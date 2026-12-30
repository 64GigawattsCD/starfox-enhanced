#include "starfox/input/coop_replay.hpp"
#include <iostream>
#include <sstream>

int main() {
    const auto parse = [](const std::string& text) {
        std::istringstream input(text);
        return starfox::input::read_coop_replay(input, "LEVEL1_1", 42);
    };
    const std::string header = "SFE_COOP_INPUT_V1 LEVEL1_1 42\n";
    const auto valid = parse(header + "0 16384 256\n1 0 512\n");
    if (valid.size() != 2 || valid[0][0] != 16384 || valid[0][1] != 256
        || valid[1][0] != 0 || valid[1][1] != 512) return 1;
    for (const auto& text : {
        std::string("SFE_COOP_INPUT_V2 LEVEL1_1 42\n0 0 0"),
        std::string("SFE_COOP_INPUT_V1 LEVEL2_1 42\n0 0 0"),
        std::string("SFE_COOP_INPUT_V1 LEVEL1_1 43\n0 0 0"),
        header, header + "1 0 0", header + "0 65536 0", header + "0 -1 0",
        header + "0 0", header + "0 0 0\n1 0", header + "0 0 0\nbad",
        header + "0 0 0\n999999999999999999999999999999999999999999"}) {
        bool rejected = false;
        try { static_cast<void>(parse(text)); }
        catch (const std::runtime_error&) { rejected = true; }
        if (!rejected) { std::cerr << "Invalid replay accepted\n"; return 1; }
    }
    std::cout << "Co-op replay format and rejection checks passed.\n";
}
