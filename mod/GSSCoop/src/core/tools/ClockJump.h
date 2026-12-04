#pragma once
// Moving the game clock for the Host tools: AGSSGameState.TimeStruct and the sky's own time.
#include <cstdint>
#include <string>

namespace gsscoop::core
{

struct GameTime
{
    std::int32_t days{};
    std::int32_t hours{};
    std::int32_t minutes{};
    float time_of_day{}; // minutes since midnight
    float sky{};         // the sky's time of day, hours times 100
    float sky_internal{};
};

inline constexpr std::int32_t k_minutes_per_day = 24 * 60;
inline constexpr std::int32_t k_morning_hour = 6;

// The clock moved on by delta minutes (forward only), rolling days over at midnight.
GameTime shifted(const GameTime& time, std::int64_t delta);
// Minutes from time until the next hour:00, today if it is still ahead, else tomorrow. Never 0.
std::int64_t minutes_until(const GameTime& time, std::int32_t hour);
// "Day 12, 06:00"
std::string clock_text(const GameTime& time);

} // namespace gsscoop::core
