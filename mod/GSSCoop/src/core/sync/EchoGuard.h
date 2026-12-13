#pragma once

namespace gsscoop::core
{

// Client: the host answers every change this machine reports with the value it ended at. While answers
// are still due, one that arrives was made before the newest change here, and applying it would put the
// older value back until the next one. Answers that never come stop counting after k_settle seconds.
class EchoGuard
{
  public:
    static constexpr double k_settle = 2.0;

    // a local change went to the host
    void sent(double now)
    {
        if (now - m_last >= k_settle)
        {
            m_due = 0;
        }
        ++m_due;
        m_last = now;
    }

    // the host sent a value, which may be one of the answers
    void heard()
    {
        if (m_due > 0)
        {
            --m_due;
        }
    }

    // a host value should wait for a newer one
    bool waiting(double now) const { return m_due > 0 && now - m_last < k_settle; }

    void reset() { m_due = 0; }

  private:
    int m_due{};
    double m_last{};
};

} // namespace gsscoop::core
