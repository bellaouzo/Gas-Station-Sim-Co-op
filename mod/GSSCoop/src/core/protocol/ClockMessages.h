#pragma once
// The game clock; part of the Message variant.
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <tuple>

namespace gsscoop::core
{

// The game clock as AGSSGameState.TimeStruct holds it, plus the sky's own clock, copied as-is.
struct TimeSyncMsg
{
    static constexpr MsgType k_type = MsgType::TimeSync;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint32_t days{};
    std::uint8_t hours{};
    std::uint8_t minutes{};
    float time_of_day{};
    float sky_time{};
    float sky_internal_time{};

    static constexpr auto k_fields =
        std::tuple{&TimeSyncMsg::days,        &TimeSyncMsg::hours,    &TimeSyncMsg::minutes,
                   &TimeSyncMsg::time_of_day, &TimeSyncMsg::sky_time, &TimeSyncMsg::sky_internal_time};
    bool valid() const
    {
        return hours < 24 && minutes < 60 && std::isfinite(time_of_day) && std::isfinite(sky_time) &&
               std::isfinite(sky_internal_time);
    }
};

} // namespace gsscoop::core
