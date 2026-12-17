#include "Check.h"
#include "core/sync/Interpolator.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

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

// into (-180, 180]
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

// NaN when there's nothing to sample
float x_at(const Interpolator& interp, double local_time)
{
    const auto pose = interp.sample(local_time);
    return pose ? pose->pos.x : std::nanf("");
}

constexpr double k_send = 0.05;
constexpr double k_frame = 1.0 / 120.0;
constexpr double k_lost = -1.0;

struct Shown
{
    double least_step{1e9};
    double worst_step{};
    double worst_error{}; // against the path played 0.1 s late
};

// Sends where(t) at 20 Hz, packet k reaching us at arrive(k), and samples every frame.
// The steps and the error are measured between from and until.
template <typename Where, typename Arrive>
Shown play(Interpolator& interp, Where where, Arrive arrive, int packets, double from, double until)
{
    Shown shown;
    std::vector<bool> pushed(static_cast<std::size_t>(packets));
    double last = 0.0;
    for (int frame = 0; frame * k_frame <= until; ++frame)
    {
        const double now = frame * k_frame;
        for (int k = 0; k < packets; ++k)
        {
            const double at = arrive(k);
            if (!pushed[static_cast<std::size_t>(k)] && at != k_lost && at <= now + 1e-9)
            {
                pushed[static_cast<std::size_t>(k)] = true;
                interp.push(snap(static_cast<std::uint32_t>(k + 1), k * k_send, static_cast<float>(where(k * k_send))),
                            now);
            }
        }
        const double x = x_at(interp, now);
        if (now > from)
        {
            shown.least_step = std::min(shown.least_step, x - last);
            shown.worst_step = std::max(shown.worst_step, std::fabs(x - last));
            shown.worst_error = std::max(shown.worst_error, std::fabs(x - where(now - 0.1)));
        }
        last = x;
    }
    return shown;
}

double walk(double t)
{
    return 200.0 * t;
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
    CHECK_NEAR(x_at(interp, 0.15), 5.0, k_eps);  // render time 0.05 = halfway
    CHECK_NEAR(x_at(interp, 0.125), 2.5, k_eps); // quarter
    CHECK_NEAR(x_at(interp, 0.2), 10.0, k_eps);  // exactly the newest snapshot
}

TEST(interp_lerp_angle_wraps_through_180)
{
    CHECK_NEAR(std::fabs(normalize_deg(lerp_angle_deg(170.0f, -170.0f, 0.5f))), 180.0, k_eps);
    CHECK_NEAR(normalize_deg(lerp_angle_deg(170.0f, -170.0f, 0.25f)), 175.0, k_eps);
    CHECK_NEAR(normalize_deg(lerp_angle_deg(170.0f, -170.0f, 0.75f)), -175.0, k_eps);
    CHECK_NEAR(normalize_deg(lerp_angle_deg(-170.0f, 170.0f, 0.25f)), -175.0, k_eps);
    CHECK_NEAR(lerp_angle_deg(10.0f, 30.0f, 0.5f), 20.0, k_eps); // no wrap needed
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
        CHECK_NEAR(std::fabs(normalize_deg(mid->rot.yaw)), 180.0, k_eps); // not 0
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
    CHECK_NEAR(x_at(interp, 0.0), 7.0, k_eps); // render time -0.1, before the buffer
    CHECK_NEAR(x_at(interp, 0.05), 7.0, k_eps);
    interp.push(snap(2, 0.1, 17.0f, 0.0f, 100.0f), 0.1);
    CHECK_NEAR(x_at(interp, 0.02), 7.0, k_eps);
}

TEST(interp_extrapolation_is_clamped)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 0.0f, 0.0f, 100.0f), 0.0);
    interp.push(snap(2, 0.1, 10.0f, 0.0f, 100.0f), 0.1);
    CHECK_NEAR(x_at(interp, 0.3), 20.0, k_eps);   // 0.1 s past the newest, follows velocity
    CHECK_NEAR(x_at(interp, 0.45), 35.0, k_eps);  // exactly at the 0.25 s limit
    CHECK_NEAR(x_at(interp, 100.0), 35.0, k_eps); // held at the limit
}

TEST(interp_drops_out_of_order_and_duplicate_seq)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 0.0f), 0.0);
    interp.push(snap(3, 0.1, 20.0f), 0.1);
    interp.push(snap(2, 0.05, 999.0f), 0.11);    // late, dropped
    interp.push(snap(3, 0.1, 555.0f), 0.12);     // duplicate, dropped
    CHECK_NEAR(x_at(interp, 0.15), 10.0, k_eps); // render 0.05, between seq 1 and 3
    CHECK_NEAR(x_at(interp, 0.2), 20.0, k_eps);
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
    // sender clock ~5000 s ahead, 30 ms latency, one packet 40 ms late
    Interpolator interp(0.1, 0.25);
    for (std::uint32_t k = 0; k < 5; ++k)
    {
        const double sender = 5000.0 + k * 0.05;
        const double jitter = k == 2 ? 0.04 : 0.0;
        const double local = 7.0 + k * 0.05 + 0.03 + jitter;
        interp.push(snap(k + 1, sender, static_cast<float>(k) * 10.0f), local);
    }
    // local 7.23 is sender 5000.2, minus the 0.1 delay gives 5000.1, so x = 20
    CHECK_NEAR(x_at(interp, 7.23), 20.0, 0.05);
    CHECK_NEAR(x_at(interp, 7.205), 15.0, 0.05);
}

TEST(interp_steady_stream_is_exact)
{
    Interpolator interp;
    const Shown shown = play(interp, walk, [](int k) { return k * k_send; }, 40, 0.3, 1.9);
    CHECK_NEAR(shown.worst_error, 0.0, 0.01);
    CHECK_NEAR(shown.least_step, 200.0 * k_frame, 0.01);
    CHECK_NEAR(shown.worst_step, 200.0 * k_frame, 0.01);
    CHECK_NEAR(interp.delay_at(1.9), 0.1, 1e-9);
}

TEST(interp_one_missed_packet_does_not_show)
{
    Interpolator interp;
    const Shown shown = play(interp, walk, [](int k) { return k == 10 ? k_lost : k * k_send; }, 40, 0.3, 1.9);
    CHECK_NEAR(shown.worst_error, 0.0, 0.01);
    CHECK_NEAR(shown.least_step, 200.0 * k_frame, 0.01);
}

TEST(interp_two_missed_packets_keep_moving)
{
    Interpolator interp;
    const auto arrive = [](int k) { return k == 10 || k == 11 ? k_lost : k * k_send; };
    const Shown shown = play(interp, walk, arrive, 40, 0.3, 1.9);
    CHECK_NEAR(shown.worst_error, 0.0, 0.01);
    CHECK_NEAR(shown.least_step, 200.0 * k_frame, 0.01); // no freeze
    CHECK_NEAR(shown.worst_step, 200.0 * k_frame, 0.01); // and no jump after it
}

// Player puppets play 0.075 s behind: still more than one 20 Hz interval plus the usual jitter.
TEST(interp_short_delay_is_smooth_with_jitter)
{
    Interpolator interp(0.075);
    const auto arrive = [](int k) {
        constexpr double late[] = {0.0, 0.015, 0.005, 0.02, 0.01};
        return k * k_send + late[k % 5];
    };
    const Shown shown = play(interp, walk, arrive, 80, 0.5, 3.9);
    CHECK(shown.least_step > 0.0);
    CHECK(shown.worst_step < 1.5 * 200.0 * k_frame);
    CHECK(interp.delay_at(3.9) >= 0.075);
    CHECK(interp.delay_at(3.9) < 0.1);
}

TEST(interp_short_delay_hides_one_missed_packet)
{
    Interpolator interp(0.075);
    const Shown shown = play(interp, walk, [](int k) { return k == 10 ? k_lost : k * k_send; }, 40, 0.3, 1.9);
    CHECK_NEAR(shown.least_step, 200.0 * k_frame, 0.01);
    CHECK_NEAR(shown.worst_step, 200.0 * k_frame, 0.01);
    CHECK_NEAR(interp.delay_at(1.9), 0.075, 1e-9);
}

TEST(interp_wrong_guess_blends_back)
{
    // walks out, turns round at 0.6 s while three packets are lost
    const auto there_and_back = [](double t) { return t < 0.6 ? 200.0 * t : 240.0 - 200.0 * t; };
    const auto arrive = [](int k) { return k >= 11 && k <= 13 ? k_lost : k * k_send; };
    Interpolator interp;
    const Shown shown = play(interp, there_and_back, arrive, 30, 0.3, 1.4);
    CHECK(shown.worst_step < 4.0); // a snap would be 20
    CHECK(shown.worst_error < 21.0);
    CHECK_NEAR(x_at(interp, 0.9), there_and_back(0.8), 0.01);
}

TEST(interp_burst_after_gap_does_not_jump)
{
    const auto speeding_up = [](double t) { return 150.0 * t * t; };
    const auto arrive = [](int k) { return k >= 10 && k <= 12 ? 13 * k_send : k * k_send; };
    Interpolator interp;
    const Shown shown = play(interp, speeding_up, arrive, 40, 0.3, 1.9);
    CHECK(shown.least_step > 0.0);
    CHECK(shown.worst_step < 2.0 * 300.0 * 1.9 * k_frame);
    CHECK(shown.worst_error < 10.0);
    CHECK_NEAR(x_at(interp, 1.9), speeding_up(1.8), 0.5);
}

TEST(interp_silence_coasts_then_returns)
{
    Interpolator interp;
    interp.push(snap(1, 0.0, 0.0f), 0.0);
    interp.push(snap(2, 0.05, 10.0f), 0.05);
    interp.push(snap(3, 0.1, 20.0f), 0.1);
    CHECK_NEAR(x_at(interp, 0.2), 20.0, k_eps);
    CHECK_NEAR(x_at(interp, 0.3), 40.0, k_eps);
    CHECK_NEAR(x_at(interp, 0.35), 50.0, k_eps);
    CHECK_NEAR(x_at(interp, 0.45), 50.0, k_eps); // held
    CHECK_NEAR(x_at(interp, 0.65), 35.0, k_eps); // on the way back
    CHECK_NEAR(x_at(interp, 1.0), 20.0, k_eps);
}

TEST(interp_stop_barely_overshoots)
{
    // the last step is half a step: it stopped between two sends and the sender went quiet
    Interpolator interp;
    interp.push(snap(1, 0.0, 0.0f), 0.0);
    interp.push(snap(2, 0.05, 10.0f), 0.05);
    interp.push(snap(3, 0.1, 20.0f), 0.1);
    interp.push(snap(4, 0.15, 25.0f), 0.15);
    float furthest = 0.0f;
    for (double now = 0.15; now < 1.0; now += k_frame)
    {
        furthest = std::max(furthest, x_at(interp, now));
    }
    CHECK_NEAR(furthest, 27.5, k_eps);
    CHECK_NEAR(x_at(interp, 1.0), 25.0, k_eps);
}

TEST(interp_no_coast_across_a_pause)
{
    Interpolator interp;
    interp.push(snap(1, 0.0, 0.0f), 0.0);
    interp.push(snap(2, 1.0, 10.0f), 1.0); // a keepalive apart, so no speed to go on
    CHECK_NEAR(x_at(interp, 1.2), 10.0, k_eps);
}

TEST(interp_teleport_after_gap_snaps)
{
    Interpolator far;
    Interpolator near;
    for (Interpolator* interp : {&far, &near})
    {
        interp->push(snap(1, 0.0, 0.0f), 0.0);
        interp->push(snap(2, 0.05, 10.0f), 0.05);
    }
    far.push(snap(3, 0.5, 5000.0f), 0.5);
    near.push(snap(3, 0.5, 60.0f), 0.5);
    CHECK_NEAR(x_at(far, 0.6), 5000.0, k_eps); // no blend left over
    CHECK(x_at(near, 0.6) < 59.0);             // still easing in
    CHECK(x_at(near, 0.6) > 50.0);
    CHECK_NEAR(x_at(near, 0.66), 60.0, k_eps);
}

TEST(interp_blend_turns_the_short_way)
{
    Interpolator interp;
    interp.push(snap(1, 0.0, 0.0f, 170.0f), 0.0);
    interp.push(snap(2, 0.05, 0.0f, 170.0f), 0.05);
    float last = 170.0f;
    for (double now = 0.25; now < 0.6; now += k_frame)
    {
        if (now >= 0.3)
        {
            interp.push(snap(3, 0.3, 0.0f, -170.0f), now); // dropped after the first time
        }
        const float yaw = normalize_deg(interp.sample(now)->rot.yaw);
        CHECK(std::fabs(yaw) > 169.9f);
        CHECK(std::fabs(normalize_deg(yaw - last)) < 3.0f);
        last = yaw;
    }
    CHECK_NEAR(last, -170.0, k_eps);
}

TEST(interp_jitter_adds_delay_then_gives_it_back)
{
    Interpolator interp;
    const auto arrive = [](int k) {
        constexpr double late[] = {0.0, 0.02, 0.045, 0.01, 0.04};
        return k * k_send + (k < 100 ? late[k % 5] : 0.0);
    };
    const Shown rough = play(interp, walk, arrive, 100, 2.0, 5.0);
    CHECK(interp.delay_at(5.0) > 0.12);
    CHECK(interp.delay_at(5.0) <= 0.2);
    CHECK(rough.least_step > 0.0);
    CHECK(rough.worst_step < 2.0 * 200.0 * k_frame);

    const Shown clean = play(interp, walk, arrive, 400, 5.0, 19.9);
    CHECK_NEAR(interp.delay_at(19.9), 0.1, 1e-9);
    CHECK(clean.least_step > 0.0);
    CHECK(clean.worst_step < 2.0 * 200.0 * k_frame);
}

TEST(interp_added_delay_is_capped)
{
    Interpolator interp;
    for (std::uint32_t k = 0; k < 100; ++k)
    {
        const double sent = k * 0.2;
        interp.push(snap(k + 1, sent, 0.0f), sent + (k % 10 ? 0.09 : 0.0));
    }
    CHECK_NEAR(interp.delay_at(20.0), 0.2, 1e-9);
}

TEST(interp_slides_across_a_jump_without_a_cut)
{
    // why cut() exists: a car still at 0 that jumps 5000 cm is shown part way between
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 0.0f), 0.0);
    interp.push(snap(2, 1.0, 0.0f), 1.0);
    interp.push(snap(3, 1.05, 5000.0f), 1.05);
    const float x = x_at(interp, 1.125);
    CHECK(x > 100.0f && x < 4900.0f);
}

TEST(interp_cut_shows_the_jump_at_once)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 0.0f), 0.0);
    interp.push(snap(2, 1.0, 0.0f), 1.0);
    CHECK_NEAR(x_at(interp, 1.05), 0.0, k_eps);
    interp.cut(snap(3, 1.05, 5000.0f), 1.05);
    for (double t = 1.05; t < 1.3; t += k_frame)
    {
        CHECK_NEAR(x_at(interp, t), 5000.0, k_eps);
    }
}

TEST(interp_cut_after_its_pose_came_unreliably)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 0.0f), 0.0);
    interp.push(snap(2, 1.0, 0.0f), 1.0);
    interp.push(snap(3, 1.05, 5000.0f), 1.05);
    interp.cut(snap(3, 1.05, 5000.0f), 1.06);
    CHECK_NEAR(x_at(interp, 1.06), 5000.0, k_eps);
    interp.push(snap(3, 1.05, 5000.0f), 1.07); // a duplicate is still dropped
    CHECK_NEAR(x_at(interp, 1.07), 5000.0, k_eps);
}

TEST(interp_cut_keeps_newer_poses_and_drops_late_older_ones)
{
    Interpolator interp(0.1, 0.25);
    interp.push(snap(1, 0.0, 0.0f), 0.0);
    interp.push(snap(2, 1.0, 0.0f), 1.0);
    interp.push(snap(4, 1.1, 5100.0f), 1.1); // the snap pose itself (seq 3) was lost
    interp.cut(snap(3, 1.05, 5000.0f), 1.12);
    CHECK_NEAR(x_at(interp, 1.12), 5000.0, k_eps);
    CHECK_NEAR(x_at(interp, 1.175), 5050.0, k_eps); // between seq 3 and 4
    interp.push(snap(2, 1.0, 0.0f), 1.18);          // late and older: ignored
    CHECK_NEAR(x_at(interp, 1.2), 5100.0, k_eps);
}

TEST(interp_cut_on_an_empty_interpolator)
{
    Interpolator interp(0.1, 0.25);
    interp.cut(snap(7, 3.0, 42.0f), 10.0);
    CHECK_NEAR(x_at(interp, 10.0), 42.0, k_eps);
    interp.push(snap(8, 3.05, 52.0f), 10.05);
    CHECK_NEAR(x_at(interp, 10.125), 47.0, k_eps);
}
