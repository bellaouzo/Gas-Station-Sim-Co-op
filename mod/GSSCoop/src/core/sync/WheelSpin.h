#pragma once
// The wheels of a vehicle another player drives, from the angles in its poses (docs/systems/vehicles.md).
// Spin carries on at the rate the last two poses show, so it stays smooth between poses and through the
// game's wrap of the angle; steering eases towards the newest pose.
#include "core/protocol/VehicleMessages.h"

#include <vector>

namespace gsscoop::core
{

class WheelSpin
{
  public:
    // A gap longer than this gives no rate: the wheel may have turned any number of times.
    static constexpr double k_max_gap = 0.5;
    // How long spin carries on past the newest pose before the wheels stop.
    static constexpr double k_coast = 0.25;

    // time is the sender's clock, now ours.
    void push(double time, double now, const std::vector<WheelAngle>& wheels);
    // The angles to show at now, spin within [-180, 180).
    const std::vector<WheelAngle>& advance(double now);
    bool empty() const { return m_target.empty(); }
    void clear() { *this = WheelSpin{}; }

  private:
    std::vector<WheelAngle> m_target;
    std::vector<float> m_rate; // spin, degrees a second
    std::vector<WheelAngle> m_shown;
    double m_sent{};
    double m_heard{};
    double m_shown_at{};
};

// a - b as the shortest turn, within [-180, 180).
float turn_between(float a, float b);

} // namespace gsscoop::core
