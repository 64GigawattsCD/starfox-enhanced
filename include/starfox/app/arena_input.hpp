#pragma once
#include "starfox/input/buttons.hpp"
#include <SDL3/SDL.h>
#include <array>

namespace starfox::app {
struct ArenaInputSample {
    std::array<input::ButtonMask,2> buttons{};
    bool pause_pressed{};
};
// Stable local-player slots; removing one pad never resets the other pad's
// edge history. Must be destroyed/closed before SDL_Quit.
class ArenaInput {
public:
    ArenaInput()=default;
    ArenaInput(const ArenaInput&)=delete;
    ArenaInput& operator=(const ArenaInput&)=delete;
    ~ArenaInput() { close(); }
    bool attach(SDL_JoystickID id);
    void detach(SDL_JoystickID id);
    void close() noexcept;
    [[nodiscard]] SDL_JoystickID device(unsigned player) const noexcept;
    [[nodiscard]] ArenaInputSample sample(std::array<input::ButtonMask,2> keyboard);
private:
    std::array<SDL_Gamepad*,2> pads_{};
    std::array<input::ButtonMask,2> previous_{};
};
}
