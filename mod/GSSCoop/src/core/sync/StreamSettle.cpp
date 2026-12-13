#include "StreamSettle.h"

namespace gsscoop::core
{

Channel StreamSettle::event()
{
    m_loose = false;
    return Channel::Reliable;
}

Channel StreamSettle::moving(double now)
{
    m_sent = true;
    m_last = now;
    m_loose = true;
    return Channel::Unreliable;
}

Channel StreamSettle::changed(double now)
{
    if (m_sent && now - m_last < m_quiet)
    {
        return moving(now);
    }
    m_sent = true;
    m_last = now;
    return event();
}

bool StreamSettle::settled(double now)
{
    if (!m_loose || now - m_last < m_quiet)
    {
        return false;
    }
    m_loose = false;
    return true;
}

void StreamSettle::reset()
{
    m_last = 0.0;
    m_sent = false;
    m_loose = false;
}

} // namespace gsscoop::core
