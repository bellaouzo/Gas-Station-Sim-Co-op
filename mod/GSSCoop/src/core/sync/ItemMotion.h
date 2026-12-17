#pragma once
// When a released item has come to rest, and when an owned item's pose is worth sending.
#include "core/Types.h"

#include <cstdint>

namespace gsscoop::core
{

// Largest change between two poses: centimetres for position, degrees for rotation.
bool pose_moved(const Vec3& a_pos, const Rot3& a_rot, const Vec3& b_pos, const Rot3& b_rot, float cm, float deg);

// The game has no "landed" call (docs/systems/interaction.md, flow J), so rest is the pose staying put.
class RestDetector
{
  public:
    static constexpr float k_still_cm = 0.5f;
    static constexpr float k_still_deg = 1.0f;
    static constexpr double k_still_for = 0.75;
    static constexpr double k_give_up = 20.0; // an item rolling about forever counts as resting here

    void start(double now, const Vec3& pos, const Rot3& rot);
    // True once the pose has stayed within the limits for k_still_for, or k_give_up after start.
    bool sample(double now, const Vec3& pos, const Rot3& rot);

  private:
    double m_started{};
    double m_still_since{};
    Vec3 m_pos;
    Rot3 m_rot;
};

// Sends at most every interval, only when the pose changed, and again after keepalive so a lost
// unreliable packet doesn't leave the receiver on an old pose.
class PoseGate
{
  public:
    static constexpr double k_keepalive = 1.0;

    bool due(double now, double interval, const Vec3& pos, const Rot3& rot);
    // For a pose sent for another reason, so the next due() compares against it.
    void mark_sent(double now, const Vec3& pos, const Rot3& rot);

  private:
    bool m_sent{};
    double m_last{};
    Vec3 m_pos;
    Rot3 m_rot;
};

// PoseGate for a pose that goes out with flags, without an interval. New flags go out at once and again on the
// next k_repeats sends: the packets are unreliable, and a pose that stands still isn't sent again for a second.
class FlagPoseGate
{
  public:
    static constexpr std::uint8_t k_repeats = 2;

    bool due(double now, const Vec3& pos, const Rot3& rot, std::uint8_t flags);
    // For a pose sent for another reason.
    void mark_sent(double now, const Vec3& pos, const Rot3& rot, std::uint8_t flags);

  private:
    void note(std::uint8_t flags);

    PoseGate m_gate;
    std::uint8_t m_flags{};
    std::uint8_t m_repeats{};
};
// The poses for an item another player moves. An owner sends at least once a second (PoseGate), so a
// long silence means its item went without a word and the copy here should stop waiting in mid-air.
class StreamWatch
{
  public:
    static constexpr double k_silence = 5.0;

    void heard(double now);
    // True once per silence, k_silence after the last pose.
    bool went_quiet(double now);
    bool quiet() const { return m_quiet; }

  private:
    double m_heard{};
    bool m_quiet{};
};

} // namespace gsscoop::core
