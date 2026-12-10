#pragma once
// When this machine sends the pose of a vehicle it drives (docs/systems/vehicles.md): a stream while it is
// driven and while it still rolls after, then one last pose.
#include "core/Types.h"
#include "ItemMotion.h"

#include <cstdint>

namespace gsscoop::core
{

struct DriveSample
{
    Vec3 pos;
    Rot3 rot;
    float hold{}; // the bucket arm, cm
    std::uint8_t flags{};
};

// Sends at most every interval, when the pose moved, the arm moved 1 cm or the flags changed, and again
// after PoseGate::k_keepalive.
class DriveGate
{
  public:
    static constexpr float k_hold_cm = 1.f;

    bool due(double now, double interval, const DriveSample& s);
    void reset() { *this = DriveGate{}; }

  private:
    PoseGate m_pose;
    double m_last{};
    float m_hold{};
    std::uint8_t m_flags{};
    bool m_sent{};
};

enum class DriveSend
{
    None,
    Stream, // unreliable, the vehicle is moving
    Last,   // reliable, it has stopped
};

class DriveOwner
{
  public:
    DriveSend sample(double now, double interval, bool driving, const DriveSample& s);
    // The game moved the vehicle here without a driver (the reset button): stream it until it rests.
    void moved(double now, const DriveSample& s);
    // Someone else drives it now; stop without a last pose.
    void cancel();
    bool active() const { return m_phase != Phase::Idle; }

  private:
    enum class Phase
    {
        Idle,
        Driving,
        Rolling,
    };

    Phase m_phase{Phase::Idle};
    DriveGate m_gate;
    RestDetector m_rest;
};

} // namespace gsscoop::core
