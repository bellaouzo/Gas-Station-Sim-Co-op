#pragma once

namespace gsscoop::core
{

// A poll that runs at most once per interval, the first time straight away.
class Every
{
  public:
    explicit constexpr Every(double interval) : m_interval(interval) {}

    bool due(double now)
    {
        if (now < m_next)
        {
            return false;
        }
        m_next = now + m_interval;
        return true;
    }
    // the next due() is true
    void reset() { m_next = 0.0; }
    // not due again until a full interval from now
    void wait(double now) { m_next = now + m_interval; }
    bool waiting(double now) const { return now < m_next; }

  private:
    double m_interval;
    double m_next{};
};

} // namespace gsscoop::core
