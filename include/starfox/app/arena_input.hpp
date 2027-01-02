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
    // Set once before attaching devices. Touch-owned slots cannot be stolen by pads.
    void reserve_touch_players(unsigned mask);
    void detach(SDL_JoystickID id);
    void close() noexcept;
    [[nodiscard]] SDL_JoystickID device(unsigned player) const noexcept;
    [[nodiscard]] ArenaInputSample sample(std::array<input::ButtonMask,2> keyboard);
    // Feed SDL transitions before sampling so press+release in one host frame
    // also survives until the next gameplay tick. Held controls remain sampled.
    void note_event(const SDL_Event& event) noexcept;
    [[nodiscard]] std::array<input::ButtonMask,2> consume_tick() noexcept;
    void discard_pending_actions() noexcept { pending_fire_={};pending_transform_={}; }
private:
    std::array<SDL_Gamepad*,2> pads_{};
    unsigned touch_players_{};
    std::array<input::ButtonMask,2> previous_{};
    std::array<input::ButtonMask,2> held_{};
    std::array<bool,2> pending_fire_{}, pending_transform_{}, trigger_down_{};
};
}
