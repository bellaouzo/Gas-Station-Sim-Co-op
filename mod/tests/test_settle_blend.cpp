#include "Check.h"
#include "core/sync/SettleBlend.h"

using namespace gsscoop::core;

namespace
{

Pose at(float x, float yaw = 0.f)
{
    Pose p;
    p.pos = {x, 0.f, 0.f};
    p.rot = {0.f, yaw, 0.f};
    return p;
}

// Holds the car at x from t0 to t1 in 60 fps steps.
void hold(SettleBlend& blend, float x, double t0, double t1)
{
    for (double t = t0; t < t1; t += 1.0 / 60.0)
    {
        blend.apply(at(x), at(x), t);
    }
}

} // namespace

TEST(settle_passes_through_while_driving)
{
    SettleBlend blend;
    for (int i = 0; i < 60; ++i)
    {
        const float x = static_cast<float>(i) * 20.f;
        CHECK_NEAR(blend.apply(at(x), at(x + 20.f), i / 60.0).pos.x, x, 1e-4);
    }
}

TEST(settle_eases_a_jump_after_standing_still)
{
    SettleBlend blend;
    hold(blend, 0.f, 0.0, 1.0);
    // The host snapped the car 40 cm; the interpolator already shows most of it.
    const Pose first = blend.apply(at(36.f), at(40.f), 1.0);
    CHECK_NEAR(first.pos.x, 0.f, 1e-4);
    CHECK_NEAR(blend.started_jump(), 40.f, 1e-3);
    const Pose mid = blend.apply(at(40.f), at(40.f), 1.0 + SettleBlend::k_blend_time / 2);
    CHECK_NEAR(mid.pos.x, 20.f, 1e-3);
    CHECK_NEAR(blend.started_jump(), 0.f, 1e-6);
    const Pose done = blend.apply(at(40.f), at(40.f), 1.0 + SettleBlend::k_blend_time);
    CHECK_NEAR(done.pos.x, 40.f, 1e-4);
}

TEST(settle_eases_a_turn_in_place)
{
    SettleBlend blend;
    hold(blend, 0.f, 0.0, 1.0);
    blend.apply(at(0.f, 1.f), at(0.f, 10.f), 1.0);
    CHECK(blend.started_jump() == 0.f); // started, but no distance to report
    const Pose mid = blend.apply(at(0.f, 10.f), at(0.f, 10.f), 1.0 + SettleBlend::k_blend_time / 2);
    CHECK_NEAR(mid.rot.yaw, 5.f, 1e-3);
}

TEST(settle_lets_a_slow_start_through)
{
    SettleBlend blend;
    hold(blend, 0.f, 0.0, 1.0);
    // Driving off: the first step from rest is small.
    CHECK_NEAR(blend.apply(at(0.5f), at(1.f), 1.0).pos.x, 0.5f, 1e-4);
    CHECK_NEAR(blend.apply(at(2.f), at(3.f), 1.05).pos.x, 2.f, 1e-4);
}

TEST(settle_shows_a_far_teleport_at_once)
{
    SettleBlend blend;
    hold(blend, 0.f, 0.0, 1.0);
    CHECK_NEAR(blend.apply(at(900.f), at(1000.f), 1.0).pos.x, 900.f, 1e-3);
    CHECK_NEAR(blend.started_jump(), 0.f, 1e-6);
}

TEST(settle_needs_the_car_still_first)
{
    SettleBlend blend;
    hold(blend, 0.f, 0.0, 1.0);
    blend.apply(at(1.f), at(1.f), 1.0);
    // Moved a moment ago, so a jump now is not after standing still.
    CHECK_NEAR(blend.apply(at(40.f), at(40.f), 1.1).pos.x, 40.f, 1e-4);
}

TEST(settle_waits_for_the_next_jump)
{
    SettleBlend blend;
    hold(blend, 0.f, 0.0, 1.0);
    blend.apply(at(30.f), at(30.f), 1.0);
    hold(blend, 30.f, 1.0 + 1.0 / 60.0, 3.0);
    CHECK_NEAR(blend.apply(at(30.f), at(30.f), 3.0).pos.x, 30.f, 1e-4);
    const Pose first = blend.apply(at(60.f), at(60.f), 3.1);
    CHECK_NEAR(first.pos.x, 30.f, 1e-4);
    CHECK_NEAR(blend.started_jump(), 30.f, 1e-3);
}

TEST(settle_reset_shows_a_teleport_as_it_comes)
{
    SettleBlend blend;
    hold(blend, 0.f, 0.0, 1.0);
    blend.reset();
    CHECK_NEAR(blend.apply(at(300.f), at(300.f), 1.0).pos.x, 300.f, 1e-4);
    CHECK_NEAR(blend.started_jump(), 0.f, 1e-6);
    CHECK_NEAR(blend.apply(at(300.f), at(300.f), 1.1).pos.x, 300.f, 1e-4);
}
