#pragma once
// The lottery machine (docs/systems/machines.md, "Implemented: lottery"); part of the Message variant.
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <tuple>

namespace gsscoop::core
{

inline constexpr std::int32_t k_max_lottery_seconds = 1'000'000;
inline constexpr std::int32_t k_max_lottery_index = 255;

// Host: its machine (ALotteryMachine) and what its screen (Lottery_WBP_C) shows, on change and to joiners.
struct LotteryScreenMsg
{
    static constexpr MsgType k_type = MsgType::LotteryScreen;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint8_t state{}; // eLotteryState: 0 ready, 1 running, 2 finished
    std::int32_t preset{};
    float earnings{};
    std::int32_t seconds{};
    std::int32_t name_index{};
    float multiplier{};
    std::int32_t page{};   // the screen's WidgetSwitcher_0 index
    std::int32_t choice{}; // the screen's CurrentParametersIndex

    static constexpr auto k_fields =
        std::tuple{&LotteryScreenMsg::state,   &LotteryScreenMsg::preset,     &LotteryScreenMsg::earnings,
                   &LotteryScreenMsg::seconds, &LotteryScreenMsg::name_index, &LotteryScreenMsg::multiplier,
                   &LotteryScreenMsg::page,    &LotteryScreenMsg::choice};
    bool valid() const
    {
        const auto index = [](std::int32_t v) { return v >= 0 && v <= k_max_lottery_index; };
        return state <= 2 && index(preset) && std::isfinite(earnings) && std::fabs(earnings) < 1e9f && seconds >= 0 &&
               seconds <= k_max_lottery_seconds && name_index >= 0 && name_index <= 10'000 &&
               std::isfinite(multiplier) && index(page) && index(choice);
    }
    bool operator==(const LotteryScreenMsg&) const = default;
};

} // namespace gsscoop::core
