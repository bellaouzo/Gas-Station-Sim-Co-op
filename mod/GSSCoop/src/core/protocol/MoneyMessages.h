#pragma once
// The shared balance; part of the Message variant.
#include "MsgType.h"

#include <cmath>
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

} // namespace gsscoop::core
