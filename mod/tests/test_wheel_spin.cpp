#include "Check.h"
#include "core/sync/WheelSpin.h"

#include <cmath>
#include <vector>

using namespace gsscoop::core;

namespace
{

std::vector<WheelAngle> one(float spin, float steer = 0.f)
{
    return {WheelAngle{spin, steer}};
}

bool near(float a, float b, float tolerance = 0.5f)
{
    return std::fabs(turn_between(a, b)) <= tolerance;
}

} // namespace

TEST(wheel_turn_between_takes_the_short_way)
{
    CHECK(near(turn_between(170.f, -170.f), -20.f, 0.01f));
    CHECK(near(turn_between(-170.f, 170.f), 20.f, 0.01f));
    CHECK(near(turn_between(-1790.f, 1790.f), 20.f, 0.01f)); // PhysX wraps at ten turns
    CHECK(near(turn_between(10.f, 10.f), 0.f, 0.01f));
}

TEST(wheel_spin_shows_the_first_pose_at_once)
{
    WheelSpin w;
    CHECK(w.empty());
    w.push(5.0, 100.0, one(390.f, 20.f));
    const auto& shown = w.advance(100.0);
    CHECK(shown.size() == 1);
    CHECK(near(shown[0].spin, 30.f, 0.01f));
    CHECK(shown[0].steer == 20.f);
}

TEST(wheel_spin_carries_on_between_poses_and_through_the_wrap)
{
    WheelSpin w;
    w.push(0.0, 10.0, one(160.f));
    w.push(0.05, 10.05, one(-180.f)); // 20 degrees on: 400 a second
    float last = w.advance(10.05)[0].spin;
    for (int i = 1; i <= 4; ++i)
    {
        const float now = w.advance(10.05 + 0.01 * i)[0].spin;
        const float step = turn_between(now, last);
        CHECK(step > 2.f && step < 6.f); // forwards, about 4 a frame
        last = now;
    }
    CHECK(near(last, -164.f, 3.f));
}

TEST(wheel_spin_stops_once_the_poses_stop)
{
    WheelSpin w;
    w.push(0.0, 0.0, one(0.f));
    w.push(0.05, 0.05, one(10.f));
    double t = 0.05;
    for (; t < 1.0; t += 0.016)
    {
        w.advance(t);
    }
    const float a = w.advance(t)[0].spin;
    const float b = w.advance(t + 0.1)[0].spin;
    CHECK(near(a, b, 0.01f));
    CHECK(near(a, 10.f + 200.f * static_cast<float>(WheelSpin::k_coast), 1.f));
}

TEST(wheel_spin_after_a_long_gap_eases_without_a_rate)
{
    WheelSpin w;
    w.push(0.0, 0.0, one(0.f));
    w.push(2.0, 2.0, one(90.f)); // a keepalive a while later: any number of turns, so no rate
    float shown = 0.f;
    for (double t = 2.0; t < 3.0; t += 0.016)
    {
        shown = w.advance(t)[0].spin;
    }
    CHECK(near(shown, 90.f, 1.f));
}

TEST(wheel_spin_eases_steering_and_drops_old_poses)
{
    WheelSpin w;
    w.push(1.0, 1.0, one(0.f, 0.f));
    w.push(1.05, 1.05, one(0.f, 30.f));
    const float early = w.advance(1.07)[0].steer;
    CHECK(early > 0.f && early < 30.f);
    for (double t = 1.07; t < 2.0; t += 0.016)
    {
        w.advance(t);
    }
    CHECK(std::fabs(w.advance(2.0)[0].steer - 30.f) < 0.1f);
    w.push(1.02, 2.0, one(0.f, -30.f)); // older than the newest
    CHECK(std::fabs(w.advance(2.5)[0].steer - 30.f) < 0.1f);
    w.push(3.0, 3.0, {WheelAngle{}, WheelAngle{}}); // another vehicle layout starts over
    CHECK(w.advance(3.0).size() == 2);
}
