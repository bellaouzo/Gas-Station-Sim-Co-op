#pragma once
// snapshot interpolation for a remote player; a running min offset maps sender time onto our clock
#include "core/Types.h"

#include <cstdint>
#include <deque>
#include <optional>

namespace gsscoop::core
{

class Interpolator
{
  public:
    explicit Interpolator(double delay = 0.1, double max_extrapolation = 0.25);

    // Out-of-order or duplicate snapshots (by seq) are dropped.
    void push(const PlayerTransform& snapshot, double local_time);

    // Pose to show at local_time, or nullopt before the first snapshot.
    std::optional<Pose> sample(double local_time) const;
    std::optional<Pose> newest() const;

  private:
    double m_delay;
    double m_max_extrapolation;
    double m_offset{}; // local_time - sender_time, tracking the smallest (least-delayed) value
    bool m_has_offset{};
    std::uint32_t m_last_seq{};
    std::deque<PlayerTransform> m_snapshots;
};

// Exposed for tests.
float lerp_angle_deg(float a, float b, float t);
Pose lerp_pose(const Pose& a, const Pose& b, float t);

} // namespace gsscoop::core
