#include "ClockJump.h"

#include <cmath>
#include <format>

namespace gsscoop::core
{
namespace
{

float wrapped(float value, float period)
{
    const float out = std::fmod(value, period);
    return out < 0.f ? out + period : out;
}

} // namespace

GameTime shifted(const GameTime& time, std::int64_t delta)
{
    if (delta <= 0)
    {
        return time;
    }
    const std::int64_t start = std::int64_t{time.hours} * 60 + time.minutes;
    const std::int64_t total = start + delta;
    GameTime out = time;
    out.days = static_cast<std::int32_t>(time.days + total / k_minutes_per_day);
    const auto in_day = static_cast<std::int32_t>(total % k_minutes_per_day);
    out.hours = in_day / 60;
    out.minutes = in_day % 60;
    out.time_of_day = static_cast<float>(in_day);
    // The sky counts the hour in hundreds; moved by the same amount so it keeps whatever offset it had.
    const float sky_step = static_cast<float>(delta % k_minutes_per_day) * 100.f / 60.f;
    out.sky = wrapped(time.sky + sky_step, 2400.f);
    out.sky_internal = wrapped(time.sky_internal + sky_step, 2400.f);
    return out;
}

std::int64_t minutes_until(const GameTime& time, std::int32_t hour)
{
    const std::int64_t now = std::int64_t{time.hours} * 60 + time.minutes;
    const std::int64_t target = std::int64_t{hour} * 60;
    return target > now ? target - now : target + k_minutes_per_day - now;
}

std::string clock_text(const GameTime& time)
{
    return std::format("Day {}, {:02}:{:02}", time.days, time.hours, time.minutes);
}

} // namespace gsscoop::core
