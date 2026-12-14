#pragma once
// When this machine sends the pose of a vehicle it drives (docs/systems/vehicles.md): a stream while it is
// driven and while it still rolls after, then one last pose. And who the other machines show in the seat.
#include "core/Types.h"
#include "ItemMotion.h"

#include <cstdint>
#include <map>

namespace gsscoop::core
{

struct DriveSample
{
    Vec3 pos;
    Rot3 rot;
    float hold{}; // the bucket arm, 0 to TargetHoldDistance (2.5 while it fills)
    float target_hold{};
    std::uint8_t flags{};
    float steer{}; // the steering axis, which turns the wheels without moving the vehicle
    float heat{};  // overheat over its limit, 0 to 1; the boost heats the exhaust while standing still too
};

// Sends at most every interval, when the pose moved, the arm, steering or heat moved or the flags changed, and
// again after PoseGate::k_keepalive.
class DriveGate
{
  public:
    static constexpr float k_hold_step = 0.01f;
    static constexpr float k_steer_step = 0.05f;
    static constexpr float k_heat_step = 0.02f;

    bool due(double now, double interval, const DriveSample& s);
    void reset() { *this = DriveGate{}; }

  private:
    PoseGate m_pose;
    double m_last{};
    float m_hold{};
    float m_target_hold{};
    float m_steer{};
    float m_heat{};
    std::uint8_t m_flags{};
    bool m_sent{};
};

enum class DriveSend
{
    None,
    Stream, // unreliable, the vehicle is moving
    Seat,   // reliable, the driver just got in or out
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

// Who sits in a player vehicle on the machines that don't drive it: the seat lock's holder, unless that
// player's own poses already say they got out (the lock release comes later); without a holder, the player
// whose poses say they sit in it.
class DriverSeats
{
  public:
    // A pose from a player. True when it gets in or out, or another player's poses take over.
    bool heard(NetId vehicle, PlayerId from, bool seated);
    PlayerId driver(NetId vehicle, PlayerId lock_holder) const;
    void drop_player(PlayerId id);
    void clear() { m_streams.clear(); }

  private:
    struct Stream
    {
        PlayerId player{k_no_player};
        bool seated{};
    };

    std::map<NetId, Stream> m_streams;
};

} // namespace gsscoop::core
