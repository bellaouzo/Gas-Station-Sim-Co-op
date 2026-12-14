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
    // The sender jumped to snapshot: older snapshots are dropped, so it is shown there at once instead of
    // sliding across. Newer ones already pushed are kept.
    void cut(const PlayerTransform& snapshot, double local_time);

    // Pose to show at local_time, or nullopt before the first snapshot.
    std::optional<Pose> sample(double local_time) const;
    std::optional<Pose> newest() const;

    // The delay in use at local_time: the one given, plus up to 0.1 s while packets arrive unevenly.
    double delay_at(double local_time) const;

  private:
    std::optional<Pose> track(double local_time) const;
    Pose past_newest(double ahead) const;
    double extra_delay(double local_time) const;
    void measure_arrival(double lateness, double local_time);
    void blend_from(const Pose& shown, const Pose& old_track, double local_time);

    double m_delay;
    double m_max_extrapolation;
    double m_offset{}; // local_time - sender_time, tracking the smallest (least-delayed) value
    bool m_has_offset{};
    std::uint32_t m_last_seq{};
    std::deque<PlayerTransform> m_snapshots;

    double m_lateness{}; // smoothed arrival lateness against m_offset
    double m_extra{};    // delay added at m_extra_time, moving towards m_extra_target
    double m_extra_target{};
    double m_extra_time{};

    // What sample() adds to the track, fading out, after a push moved the track under the shown pose.
    Vec3 m_blend_pos;
    Rot3 m_blend_rot;
    double m_blend_start{};
    bool m_blending{};
};

// Exposed for tests.
float lerp_angle_deg(float a, float b, float t);
Pose lerp_pose(const Pose& a, const Pose& b, float t);

} // namespace gsscoop::core
