#include "IntroState.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gsscoop::core
{

void IntroState::on_map_load()
{
    *this = IntroState{};
}

void IntroState::on_world_seen(bool intro_map, bool from_save, std::optional<bool> game_loading, double now)
{
    if (std::exchange(m_seen, true) || m_phase != Phase::None || from_save || game_loading.value_or(false))
    {
        return;
    }
    m_new_game = true;
    // Only DemoMapka has the intro; a new game elsewhere starts at once.
    enter(intro_map ? Phase::Running : Phase::Done, now);
}

void IntroState::on_begin_play(bool game_loading, double now)
{
    if (!game_loading && m_phase == Phase::None)
    {
        m_new_game = true;
        enter(Phase::Running, now);
    }
}

void IntroState::on_sequence_finished(double now)
{
    if (m_phase == Phase::None || m_phase == Phase::Running)
    {
        m_new_game = true;
        enter(Phase::WakingUp, now);
    }
}

void IntroState::on_game_started(double now)
{
    if (running())
    {
        enter(Phase::Done, now);
        m_ended_at = now;
    }
}

bool IntroState::tick(double now)
{
    const double limit = m_phase == Phase::Running    ? k_running_limit
                         : m_phase == Phase::WakingUp ? k_waking_limit
                                                      : 0.0;
    if (limit <= 0.0 || now - m_since <= limit)
    {
        return false;
    }
    enter(Phase::Done, now);
    m_ended_at = now;
    return true;
}

bool IntroState::holds_world(double now) const
{
    return running() || (m_ended_at && now < *m_ended_at + k_save_delay);
}

bool IntroState::fresh(double now) const
{
    return m_ended_at && now - *m_ended_at < k_fresh_seconds;
}

std::uint16_t IntroState::seconds_left(double now) const
{
    if (!holds_world(now))
    {
        return 0;
    }
    double until = 0.0;
    switch (m_phase)
    {
    case Phase::Running:
        until = m_since + k_sequence_seconds + k_create_ui_delay + k_save_delay;
        break;
    case Phase::WakingUp:
        until = m_since + k_create_ui_delay + k_save_delay;
        break;
    default:
        until = m_ended_at.value_or(now) + k_save_delay;
        break;
    }
    return static_cast<std::uint16_t>(std::clamp(std::ceil(until - now), 1.0, 600.0));
}

void IntroState::enter(Phase phase, double now)
{
    m_phase = phase;
    m_since = now;
}

} // namespace gsscoop::core
