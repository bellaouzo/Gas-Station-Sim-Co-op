#include "Check.h"
#include "core/session/PoseStream.h"
#include "core/sync/Interpolator.h"
#include "core/sync/ItemMotion.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

using namespace gsscoop::core;

namespace
{

constexpr double k_send = 0.05;
constexpr double k_frame = 1.0 / 120.0;
constexpr double k_delay = 0.075;

Pose at(float x, float vel_x = 0.f)
{
    Pose p;
    p.pos = {x, 0.f, 0.f};
    p.vel = {vel_x, 0.f, 0.f};
    return p;
}

// Stands at 0 until start, then walks at 200 cm/s.
double stand_then_walk(double t, double start)
{
    return t <= start ? 0.0 : 200.0 * (t - start);
}

struct Run
{
    std::vector<double> shown; // one per frame
    int packets{};
};

// Samples the path at 20 Hz like the controller does, sends what the stream (or, ungated, every sample)
// says with no network delay, and plays it back.
Run play(double start, double until, bool gated)
{
    Run run;
    PoseStream stream;
    Interpolator interp(k_delay);
    std::uint32_t seq = 0;
    double next_sample = 0.0;
    float last_x = 0.f;
    for (int frame = 0; frame * k_frame <= until; ++frame)
    {
        const double now = frame * k_frame;
        if (now + 1e-9 >= next_sample)
        {
            const double t = next_sample;
            next_sample += k_send;
            const auto x = static_cast<float>(stand_then_walk(t, start));
            const Pose pose = at(x, static_cast<float>((x - last_x) / k_send));
            last_x = x;
            PoseStream::Sends sends;
            if (gated)
            {
                sends = stream.offer(pose, t);
            }
            else
            {
                sends.items[sends.count++] = {pose, t};
            }
            for (std::size_t i = 0; i < sends.count; ++i)
            {
                interp.push(PlayerTransform{2, ++seq, sends.items[i].time, sends.items[i].pose}, now);
                ++run.packets;
            }
        }
        const auto pose = interp.sample(now);
        run.shown.push_back(pose ? pose->pos.x : 0.0);
    }
    return run;
}

} // namespace

TEST(pose_stream_sends_every_sample_while_moving)
{
    PoseStream stream;
    for (int k = 0; k < 40; ++k)
    {
        const auto sends = stream.offer(at(10.f * static_cast<float>(k), 200.f), k * k_send);
        CHECK_EQ(sends.count, std::size_t{1});
        CHECK_NEAR(sends.items[0].time, k * k_send, 1e-9);
        CHECK_NEAR(sends.items[0].pose.pos.x, 10.0 * k, 1e-4);
    }
}

TEST(pose_stream_sends_a_stop_once_then_only_the_keepalive)
{
    PoseStream stream;
    CHECK_EQ(stream.offer(at(0.f, 200.f), 0.0).count, std::size_t{1});
    CHECK_EQ(stream.offer(at(10.f, 200.f), 0.05).count, std::size_t{1});

    // Stopped: the same place again, sent once with no velocity so the receiver doesn't carry on.
    const auto stop = stream.offer(at(10.f, 0.f), 0.10);
    CHECK_EQ(stop.count, std::size_t{1});
    CHECK_NEAR(stop.items[0].pose.vel.x, 0.0, 1e-9);
    CHECK_NEAR(stop.items[0].pose.pos.x, 10.0, 1e-4);

    int sent = 0;
    double sent_at = 0.0;
    for (int k = 3; k <= 24; ++k)
    {
        const auto sends = stream.offer(at(10.f), k * k_send);
        if (sends.count > 0)
        {
            ++sent;
            sent_at = sends.items[0].time;
        }
    }
    CHECK_EQ(sent, 1);
    CHECK_NEAR(sent_at, 0.10 + PoseGate::k_keepalive, k_send);
}

TEST(pose_stream_ignores_a_tremble_but_not_a_turn)
{
    PoseStream stream;
    stream.offer(at(0.f), 0.0);
    CHECK_EQ(stream.offer(at(0.05f), 0.05).count, std::size_t{0});
    Pose turned = at(0.f);
    turned.rot.yaw = 5.f;
    CHECK_EQ(stream.offer(turned, 0.10).count, std::size_t{2});
}

TEST(pose_stream_sends_the_resting_pose_again_before_the_first_move)
{
    PoseStream stream;
    stream.offer(at(0.f), 0.0);
    for (int k = 1; k <= 10; ++k)
    {
        CHECK_EQ(stream.offer(at(0.f), k * k_send).count, std::size_t{0});
    }
    const auto sends = stream.offer(at(10.f, 200.f), 0.55);
    CHECK_EQ(sends.count, std::size_t{2});
    CHECK_NEAR(sends.items[0].time, 0.50, 1e-9);
    CHECK_NEAR(sends.items[0].pose.pos.x, 0.0, 1e-9);
    CHECK_NEAR(sends.items[0].pose.vel.x, 0.0, 1e-9);
    CHECK_NEAR(sends.items[1].time, 0.55, 1e-9);
    CHECK_NEAR(sends.items[1].pose.pos.x, 10.0, 1e-4);

    // Nothing was left out between the last two sends, so nothing is repeated.
    CHECK_EQ(stream.offer(at(20.f, 200.f), 0.60).count, std::size_t{1});
}

TEST(pose_stream_reset_sends_the_next_pose)
{
    PoseStream stream;
    stream.offer(at(0.f), 0.0);
    CHECK_EQ(stream.offer(at(0.f), 0.05).count, std::size_t{0});
    stream.reset();
    CHECK_EQ(stream.offer(at(0.f), 0.10).count, std::size_t{1});
}

TEST(pose_stream_first_move_after_a_rest_plays_like_the_full_stream)
{
    // The walk starts 0.63 s in, between two samples and long after the last pose a gated sender sent.
    const Run full = play(0.63, 2.0, false);
    const Run gated = play(0.63, 2.0, true);
    CHECK(gated.packets < full.packets);
    CHECK_EQ(gated.shown.size(), full.shown.size());
    double worst = 0.0, worst_step = 0.0;
    for (std::size_t i = 0; i < gated.shown.size() && i < full.shown.size(); ++i)
    {
        worst = std::max(worst, std::fabs(gated.shown[i] - full.shown[i]));
        if (i > 0)
        {
            worst_step = std::max(worst_step, std::fabs(gated.shown[i] - gated.shown[i - 1]));
        }
    }
    CHECK_NEAR(worst, 0.0, 0.5);
    CHECK(worst_step < 2.0 * 200.0 * k_frame);
}

TEST(pose_stream_standing_still_costs_a_packet_a_second)
{
    const Run gated = play(100.0, 10.0, true);
    CHECK(gated.packets >= 9 && gated.packets <= 12);
}
