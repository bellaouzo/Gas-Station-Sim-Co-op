#pragma once
#include <cstdint>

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
        arm(now);
        return true;
    }
    // the next due() is true
    void reset() { m_next = 0.0; }
    // After a run: due again one interval on. Before it is due: not until a full interval from now.
    void wait(double now) { arm(now); }
    bool waiting(double now) const { return now < m_next; }

  private:
    void arm(double now)
    {
        const double late = now - m_next;
        if (m_next <= 0.0)
        {
            // Timers with the same interval all start in one frame and would share every frame after it,
            // so each puts its second run off by its own part of an interval.
            m_next = now + m_interval * (1.0 + phase());
        }
        else if (late >= 0.0 && late < m_interval * 0.5 && late < k_frame_late)
        {
            // Counted from when it was due, not from this frame: a 20 Hz timer stays 20 Hz when frames
            // don't divide the interval, and timers keep their distance from each other.
            m_next += m_interval;
        }
        else
        {
            m_next = now + m_interval;
        }
    }

    double phase() const
    {
        const std::uint64_t bits = (reinterpret_cast<std::uintptr_t>(this) >> 3) * 0x9E3779B97F4A7C15ull;
        return static_cast<double>(bits >> 40) / static_cast<double>(1ull << 24);
    }

    static constexpr double k_frame_late = 0.1;

    double m_interval;
    double m_next{};
};

} // namespace gsscoop::core
