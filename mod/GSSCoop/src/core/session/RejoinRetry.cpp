#include "RejoinRetry.h"

namespace gsscoop::core
{

bool should_rejoin(const ev::Ended& ended)
{
    return ended.was_joined && ended.reached_host && ended.lost;
}

void RejoinRetry::start(double until)
{
    m_active = true;
    m_until = until;
    m_next = 0;
    m_attempts = 0;
}

bool RejoinRetry::due(double now, bool idle)
{
    if (!m_active || !idle || now < m_next || now > m_until)
    {
        return false;
    }
    m_next = now + k_rejoin_retry_seconds;
    ++m_attempts;
    return true;
}

} // namespace gsscoop::core
