#include "VehicleCall.h"

namespace gsscoop::core
{

void VehicleCall::want()
{
    m_wanted = true;
    m_told_wait = false;
}

VehicleCall::Step VehicleCall::update(const Seen& seen, double now)
{
    const bool arrived = m_on_road && !*m_on_road && seen.on_road;
    m_on_road = seen.on_road;
    if (!seen.queued)
    {
        m_in_queue_since.reset();
    }
    else if (!m_in_queue_since)
    {
        m_in_queue_since = now;
    }
    if (arrived)
    {
        m_wanted = false;
        m_queued_at.reset();
        return Step::Spawned;
    }
    if (m_queued_at && !seen.queued && !seen.on_road && now - *m_queued_at >= k_spawn_grace)
    {
        m_queued_at.reset();
        return Step::Lost;
    }
    if (!m_wanted)
    {
        return Step::None;
    }
    if (seen.queued)
    {
        m_wanted = false;
        return Step::AlreadyQueued;
    }
    if (seen.on_road)
    {
        if (m_told_wait)
        {
            return Step::None;
        }
        m_told_wait = true;
        return Step::WaitForRoad;
    }
    return now >= m_retry_at ? Step::Queue : Step::None;
}

void VehicleCall::queued(double now)
{
    m_wanted = false;
    m_queued_at = now;
    m_in_queue_since = now;
}

bool VehicleCall::worth_waiting(double now) const
{
    return m_in_queue_since && now - *m_in_queue_since < k_queue_patience;
}

bool VehicleCall::cancel()
{
    m_wanted = false;
    const bool mine = m_queued_at.has_value();
    m_queued_at.reset();
    return mine;
}

} // namespace gsscoop::core
