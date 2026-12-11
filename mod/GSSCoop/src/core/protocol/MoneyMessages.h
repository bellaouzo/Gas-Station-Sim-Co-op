#pragma once
// The shared balance; part of the Message variant.
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

struct MoneyStateMsg
{
    static constexpr MsgType k_type = MsgType::MoneyState;
    static constexpr Direction k_dir = Direction::ToClient;
    float balance{};

    static constexpr auto k_fields = std::tuple{&MoneyStateMsg::balance};
    bool valid() const { return std::isfinite(balance); }
};

struct MoneyDeltaMsg
{
    static constexpr MsgType k_type = MsgType::MoneyDelta;
    static constexpr Direction k_dir = Direction::ToHost;
    float delta{};

    static constexpr auto k_fields = std::tuple{&MoneyDeltaMsg::delta};
    bool valid() const { return std::isfinite(delta); }
};

inline constexpr float k_max_popup_money = 100000.f;
inline constexpr std::size_t k_max_popup_task = 256;
inline constexpr std::uint8_t k_economy_type_max = 35; // EEconomyDetailedYieldType::NOT_RELEVANT

// The "+$" the host's game shows when a customer pays (NPC_MONEY_WIDGET_C), for clients to show too.
struct MoneyPopupMsg
{
    static constexpr MsgType k_type = MsgType::MoneyPopup;
    static constexpr Direction k_dir = Direction::ToClient;
    float money{};
    std::string task; // the paying task's class path, for the icon; may be empty
    std::uint8_t economy{};

    static constexpr auto k_fields = std::tuple{&MoneyPopupMsg::money, &MoneyPopupMsg::task, &MoneyPopupMsg::economy};
    bool valid() const
    {
        return std::isfinite(money) && money > -k_max_popup_money && money < k_max_popup_money &&
               task.size() <= k_max_popup_task && economy <= k_economy_type_max;
    }
};

} // namespace gsscoop::core
