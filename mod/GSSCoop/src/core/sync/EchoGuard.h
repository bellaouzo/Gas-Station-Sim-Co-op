#pragma once
#include "core/Types.h"

#include <cstdint>

namespace gsscoop::core
{

// Numbers the changes a client reports, so the host's answer can name the change it answers. Never 0,
// which marks a host value that answers nothing.
class ChangeSeq
{
  public:
    std::uint32_t next()
    {
        if (++m_last == 0)
        {
            ++m_last;
        }
        return m_last;
    }

  private:
    std::uint32_t m_last{};
};

// The change a host value answers, if it answers one of this machine's; 0 if it was made by someone else.
inline std::uint32_t answered_here(PlayerId self, PlayerId by, std::uint32_t seq)
{
    return self != k_no_player && by == self ? seq : 0;
}

// Client: the host answers every change this machine reports with the value it ended at. Until the answer
// to the newest change arrives, any host value was made before that change, and applying it would put the
// older value back until the answer. Answers that never come stop counting after k_settle seconds.
class EchoGuard
{
  public:
    static constexpr double k_settle = 2.0;

    // a local change numbered seq went to the host
    void sent(std::uint32_t seq, double now)
    {
        m_seq = seq;
        m_last = now;
        m_due = true;
    }

    // a host value arrived; seq is the change here it answers, or 0
    void heard(std::uint32_t seq)
    {
        // an answer to an older change still leaves the newest one due; the difference handles wrapping
        if (seq != 0 && static_cast<std::int32_t>(seq - m_seq) >= 0)
        {
            m_due = false;
        }
    }

    // a host value should wait for a newer one
    bool waiting(double now) const { return m_due && now - m_last < k_settle; }

    void reset() { m_due = false; }

  private:
    std::uint32_t m_seq{};
    double m_last{};
    bool m_due{};
};

} // namespace gsscoop::core
