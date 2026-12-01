#include "Check.h"

#include "core/Interpolator.h"

#include <cmath>
#include <cstdint>

using namespace gsscoop::core;

namespace
{

constexpr double k_eps = 1e-3;

PlayerTransform snap(std::uint32_t seq, double time, float x, float yaw = 0.0f, float vel_x = 0.0f)
{
    PlayerTransform t;
    t.id = 2;
    t.seq = seq;
    t.time = time;
    t.pose.pos = {x, 0.0f, 0.0f};
    t.pose.rot = {0.0f, yaw, 0.0f};
    t.pose.vel = {vel_x, 0.0f, 0.0f};
    return t;
}

// Map any angle into (-180, 180].
float normalize_deg(float a)
{
    a = std::fmod(a, 360.0f);
    if (a > 180.0f)
    {
        a -= 360.0f;
    }
    else if (a <= -180.0f)
    {
        a += 360.0f;
    }
    return a;
}

// Sample x at local_time, or NaN when there is nothing to sample.
float x_at(const Interpolator& interp, double local_time)
{
    const auto pose = interp.sample(local_time);
    return pose ? pose->pos.x : std::nanf("");
}

} // namespace

TEST(interp_empty_returns_nullopt)
{
    const Interpolator interp;
    CHECK(!interp.sample(1.0).has_value());
}

TEST(interp_midpoint_lerp)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 0.0f), 0.0);
    interp.push(snap(2, 0.1, 10.0f), 0.1);
    CHECK_NEAR(x_at(interp, 0.15), 5.0, k_eps);   // render time 0.05 = halfway
    CHECK_NEAR(x_at(interp, 0.125), 2.5, k_eps);  // quarter
    CHECK_NEAR(x_at(interp, 0.2), 10.0, k_eps);   // exactly the newest snapshot
}

TEST(interp_lerp_angle_wraps_through_180)
{
    CHECK_NEAR(std::fabs(normalize_deg(lerp_angle_deg(170.0f, -170.0f, 0.5f))), 180.0, k_eps);
    CHECK_NEAR(normalize_deg(lerp_angle_deg(170.0f, -170.0f, 0.25f)), 175.0, k_eps);
    CHECK_NEAR(normalize_deg(lerp_angle_deg(170.0f, -170.0f, 0.75f)), -175.0, k_eps);
    CHECK_NEAR(normalize_deg(lerp_angle_deg(-170.0f, 170.0f, 0.25f)), -175.0, k_eps);
    CHECK_NEAR(lerp_angle_deg(10.0f, 30.0f, 0.5f), 20.0, k_eps);  // no wrap needed
    CHECK_NEAR(normalize_deg(lerp_angle_deg(350.0f, 10.0f, 0.5f)), 0.0, k_eps);
}

TEST(interp_yaw_wraparound_in_buffer)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 0.0f, 170.0f), 0.0);
    interp.push(snap(2, 0.1, 0.0f, -170.0f), 0.1);
    const auto mid = interp.sample(0.15);
    CHECK(mid.has_value());
    if (mid)
    {
        CHECK_NEAR(std::fabs(normalize_deg(mid->rot.yaw)), 180.0, k_eps);  // not 0
    }
    const auto quarter = interp.sample(0.125);
    CHECK(quarter.has_value());
    if (quarter)
    {
        CHECK_NEAR(normalize_deg(quarter->rot.yaw), 175.0, k_eps);
    }
}

TEST(interp_holds_first_pose_before_buffer_starts)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 7.0f, 0.0f, 100.0f), 0.0);
    CHECK_NEAR(x_at(interp, 0.0), 7.0, k_eps);    // render time -0.1: before the buffer
    CHECK_NEAR(x_at(interp, 0.05), 7.0, k_eps);
    interp.push(snap(2, 0.1, 17.0f, 0.0f, 100.0f), 0.1);
    CHECK_NEAR(x_at(interp, 0.02), 7.0, k_eps);
}

TEST(interp_extrapolation_is_clamped)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 0.0f, 0.0f, 100.0f), 0.0);
    interp.push(snap(2, 0.1, 10.0f, 0.0f, 100.0f), 0.1);
    CHECK_NEAR(x_at(interp, 0.3), 20.0, k_eps);    // 0.1 s past the newest: follows velocity
    CHECK_NEAR(x_at(interp, 0.45), 35.0, k_eps);   // exactly at the 0.25 s limit
    CHECK_NEAR(x_at(interp, 100.0), 35.0, k_eps);  // far past: held at the limit
}

TEST(interp_drops_out_of_order_and_duplicate_seq)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 0.0f), 0.0);
    interp.push(snap(3, 0.2, 20.0f), 0.2);
    interp.push(snap(2, 0.1, 999.0f), 0.21);  // late: dropped
    interp.push(snap(3, 0.2, 555.0f), 0.22);  // duplicate: dropped
    CHECK_NEAR(x_at(interp, 0.2), 10.0, k_eps);  // render 0.1: between seq 1 and 3
    CHECK_NEAR(x_at(interp, 0.3), 20.0, k_eps);
}

TEST(interp_seq_wraparound_is_newer)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(0xFFFFFFFFu, 0.0, 0.0f), 0.0);
    interp.push(snap(0, 0.1, 10.0f), 0.1);
    CHECK_NEAR(x_at(interp, 0.15), 5.0, k_eps);
}

TEST(interp_constant_clock_offset)
{
    // Sender clock is ~5000 s ahead of ours; latency 30 ms; one packet arrives 40 ms late.
    Interpolator interp(0.1, 0.25);
    for (std::uint32_t k = 0; k < 5; ++k)
    {
        const double sender = 5000.0 + k * 0.05;
        const double jitter = k == 2 ? 0.04 : 0.0;
        const double local = 7.0 + k * 0.05 + 0.03 + jitter;
        interp.push(snap(k + 1, sender, static_cast<float>(k) * 10.0f), local);
    }
    // local 7.23 -> sender 5000.2 minus 0.1 delay -> 5000.1 -> x = 20.
    CHECK_NEAR(x_at(interp, 7.23), 20.0, 0.05);
    CHECK_NEAR(x_at(interp, 7.205), 15.0, 0.05);
}
