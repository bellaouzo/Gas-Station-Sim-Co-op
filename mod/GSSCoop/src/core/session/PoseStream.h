#pragma once
// Which of the local player's sampled poses go out. A player standing still is sent once a second
// instead of at the sample rate.
#include "core/Types.h"

#include <array>
#include <cstddef>

namespace gsscoop::core
{

class PoseStream
{
  public:
    struct Sample
    {
        Pose pose;
        double time{};
    };
    struct Sends
    {
        std::array<Sample, 2> items;
        std::size_t count{};
    };

    // Takes one pose per sample interval and returns what to send for it, oldest first.
    Sends offer(const Pose& pose, double now);
    // The next pose offered is sent whatever it is, for a player who just joined.
    void reset() { *this = PoseStream{}; }

  private:
    Pose m_sent;
    double m_sent_at{};
    bool m_any{};
    bool m_sent_moving{};
    bool m_skipped{};
    double m_skipped_at{};
};

} // namespace gsscoop::core
