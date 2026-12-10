#pragma once
// The lottery machine (docs/systems/machines.md, "Implemented: lottery"). The host's machine and screen are
// the only real ones: a client's button presses are replayed on the host's screen, and every client shows
// what the host's screen shows.
#include "core/protocol/Protocol.h"

#include <cstdint>
#include <optional>
#include <span>

namespace gsscoop::core
{

// A client pressed a button on its lottery screen; args are one LotteryButton.
inline constexpr ActionId k_action_lottery_press = 150;

// In the order of the screen's bound events (ComponentBoundEvent_0 to _6).
enum class LotteryButton : std::uint8_t
{
    Left,
    Right,
    Start,
    Cancel,
    Yes,
    No,
    End,
};

inline constexpr std::uint8_t k_lottery_buttons = 7;
inline constexpr std::uint8_t k_lottery_running = 1;

const char* lottery_button_name(LotteryButton button);
std::optional<LotteryButton> lottery_button(std::span<const std::uint8_t> args);

// What a client redraws after taking the host's screen.
struct LotteryRedraw
{
    bool state{};  // the round started, ended or was reset
    bool page{};   // the screen shows another page
    bool choice{}; // another preset is picked
    bool time{};
    bool earnings{};

    bool any() const { return state || page || choice || time || earnings; }
};

LotteryRedraw lottery_redraw(const std::optional<LotteryScreenMsg>& shown, const LotteryScreenMsg& host);

// A running round never shows 0 seconds on a client, so its own machine has no timer end to act on; the
// host's finished state comes in the same message as its 0.
LotteryScreenMsg lottery_for_client(LotteryScreenMsg host);

} // namespace gsscoop::core
