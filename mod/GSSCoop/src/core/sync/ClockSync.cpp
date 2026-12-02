#include "ClockSync.h"

#include <cstdlib>

namespace gsscoop::core
{

std::int64_t total_minutes(const GameClock& c)
{
    return c.days * 24 * 60 + static_cast<std::int64_t>(c.hours) * 60 + c.minutes;
}

bool ClockSync::minute_changed(const GameClock& c)
{
    const std::int64_t now = total_minutes(c);
    if (m_last_minute == now)
    {
        return false;
    }
    m_last_minute = now;
    return true;
}

bool ClockSync::needs_snap(const GameClock& local, const GameClock& host)
{
    return std::llabs(total_minutes(local) - total_minutes(host)) >= k_snap_minutes;
}

bool ClockSync::snapped(double now)
{
    const bool repeat = m_last_snap && now - *m_last_snap < k_fight_window;
    m_last_snap = now;
    if (repeat && !m_fight_reported)
    {
        m_fight_reported = true;
        return true;
    }
    return false;
}

void ClockSync::reset()
{
    m_last_minute.reset();
    m_last_snap.reset();
    m_fight_reported = false;
}

} // namespace gsscoop::core
