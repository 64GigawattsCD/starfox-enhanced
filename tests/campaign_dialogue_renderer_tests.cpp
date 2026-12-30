#include "starfox/assets/rom.hpp"
#include "starfox/render/scaled_text_renderer.hpp"
#include "starfox/localization/ex_dialogue_catalog.hpp"
#include <iostream>
#include <stdexcept>
int main() try {
    using namespace starfox;
    const auto address=localization::ex_dialogue[0].address;
    assets::RomImage rom{std::vector<std::uint8_t>(1024*1024)};
    const auto symbols=assets::SymbolMap::parse(
        "MSCALECHARS $8000\nMARIOMSGS $8000\nFONT0WID $8000\n"
        "FONT0FON $8000\nFONT0TRN $8000\nFACEDATA $8000\nFACEDATA2 $8000\n");
    render::ScaledTextRenderer renderer{rom,symbols};
    renderer.set_language(1);
    if(renderer.translated_game_text_lines(address,224).empty())
        throw std::runtime_error("Expected the existing localized line");
    rom.mark_authored_dialogue(rom.lorom_offset(address),"radio-check");
    if(!renderer.translated_game_text_lines(address,224).empty())
        throw std::runtime_error("Authored line must use its native text fallback");
    const auto other=localization::ex_dialogue[1].address;
    if(renderer.translated_game_text_lines(other,224).empty())
        throw std::runtime_error("Unmodified lines must retain localization");
    std::cout<<"Authored dialogue localization isolation passed\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
