#include "StorySync.h"

namespace gsscoop::core
{

bool CueLog::first(StoryCueKind kind, std::uint8_t arg, double now)
{
    const auto key = std::make_pair(kind, arg);
    const auto it = m_seen.find(key);
    if (it != m_seen.end() && now - it->second < k_cue_repeat_window)
    {
        return false;
    }
    m_seen[key] = now;
    return true;
}

bool RingDebounce::observe(bool playing, double now)
{
    if (playing)
    {
        m_ringing = true;
        m_heard = now;
    }
    else if (m_ringing && now - m_heard >= k_ring_quiet)
    {
        m_ringing = false;
    }
    return m_ringing;
}

void RingDebounce::reset()
{
    m_ringing = false;
    m_heard = 0.0;
}

RingAction RingFollow::decide(bool host, bool local, double now)
{
    if (host == local)
    {
        reset();
        return RingAction::None;
    }
    if (!m_differs_since)
    {
        m_differs_since = now;
    }
    if (now - *m_differs_since < k_ring_grace || (m_acted_at && now - *m_acted_at < k_ring_retry))
    {
        return RingAction::None;
    }
    m_acted_at = now;
    return host ? RingAction::Start : RingAction::Stop;
}

void RingFollow::reset()
{
    m_differs_since.reset();
    m_acted_at.reset();
}

void ScenePlan::started_here(double now)
{
    m_started_at = now;
    m_requested_at.reset();
    m_ended_at.reset();
    m_unlock_checked = false;
}

bool ScenePlan::requested(double now)
{
    if (played() || pending() || m_given_up)
    {
        return false;
    }
    m_requested_at = now;
    return true;
}

SceneStep ScenePlan::step(bool player_free, double now)
{
    if (!m_requested_at)
    {
        return SceneStep::Wait;
    }
    if (player_free)
    {
        started_here(now);
        return SceneStep::Play;
    }
    if (now - *m_requested_at >= k_scene_max_wait)
    {
        m_requested_at.reset();
        m_given_up = true;
        return SceneStep::GiveUp;
    }
    return SceneStep::Wait;
}

void ScenePlan::ended(double now)
{
    if (m_started_at)
    {
        m_ended_at = now;
    }
}

bool ScenePlan::unlock_due(double now)
{
    if (!m_started_at || m_unlock_checked)
    {
        return false;
    }
    const bool due = m_ended_at ? now - *m_ended_at >= k_scene_unlock_after
                                : now - *m_started_at >= k_scene_max_length;
    m_unlock_checked = due;
    return due;
}

void ScenePlan::reset()
{
    m_requested_at.reset();
    m_started_at.reset();
    m_ended_at.reset();
    m_given_up = false;
    m_unlock_checked = false;
}

bool VipMarkLog::due(std::uint64_t objective, NetId vip) const
{
    return objective != 0 && vip != k_no_entity && m_marked != std::make_pair(objective, vip);
}

void VipMarkLog::marked(std::uint64_t objective, NetId vip)
{
    m_marked = std::make_pair(objective, vip);
}

} // namespace gsscoop::core
