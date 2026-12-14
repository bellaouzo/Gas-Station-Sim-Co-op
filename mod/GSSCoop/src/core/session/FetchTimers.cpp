#include "FetchTimers.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{

void FetchTimers::start(double now, double connect_timeout)
{
    *this = FetchTimers{};
    m_deadline = now + connect_timeout + k_answer_grace;
}

void FetchTimers::on_intro_wait(std::uint16_t seconds, double now)
{
    if (!m_wait_since)
    {
        m_wait_since = now;
    }
    m_wait_until = now + seconds;
    m_deadline = now + k_wait_timeout;
}

FetchTimers::GiveUp FetchTimers::tick(double now, std::uint32_t received, std::uint32_t size)
{
    if (received != m_received)
    {
        m_received = received;
        m_deadline = now + k_stall_timeout;
    }
    // once the save is coming, the stall clock alone decides
    if (m_wait_since && size == 0 && now - *m_wait_since > k_max_host_wait)
    {
        return GiveUp::IntroTooLong;
    }
    if (now <= m_deadline)
    {
        return GiveUp::No;
    }
    return size ? GiveUp::Stalled : m_wait_since ? GiveUp::HostSilent : GiveUp::NoAnswer;
}

int FetchTimers::wait_seconds_left(double now) const
{
    return static_cast<int>(std::ceil(std::max(0.0, m_wait_until - now)));
}

std::string_view give_up_text(FetchTimers::GiveUp why)
{
    switch (why)
    {
    case FetchTimers::GiveUp::NoAnswer:
        return "no answer from the host";
    case FetchTimers::GiveUp::Stalled:
        return "the download stalled";
    case FetchTimers::GiveUp::HostSilent:
        return "the host stopped answering during its intro";
    case FetchTimers::GiveUp::IntroTooLong:
        return "the host's intro never ended";
    case FetchTimers::GiveUp::No:
        break;
    }
    return {};
}

} // namespace gsscoop::core
