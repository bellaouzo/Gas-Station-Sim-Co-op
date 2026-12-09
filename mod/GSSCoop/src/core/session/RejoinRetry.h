#pragma once
// Client: when to try joining the host again after a lost connection.
#include "Session.h"

namespace gsscoop::core
{

inline constexpr double k_rejoin_retry_seconds = 15.0;

// Only a dropped connection is worth a retry; the host leaving, a kick or a refusal is final.
bool should_rejoin(const ev::Ended& ended);

class RejoinRetry
{
  public:
    void start(double until);
    void stop() { m_active = false; }
    bool active() const { return m_active; }
    bool expired(double now) const { return m_active && now > m_until; }
    // True when an attempt should start now, and counts it. idle: no join is running and the player is
    // where a join can start.
    bool due(double now, bool idle);
    int attempts() const { return m_attempts; }

  private:
    bool m_active{};
    double m_until{};
    double m_next{};
    int m_attempts{};
};

} // namespace gsscoop::core
