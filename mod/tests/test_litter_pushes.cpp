#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/LitterPushes.h"

#include <limits>
#include <optional>

using namespace gsscoop::core;

namespace
{

Pose at(float x, float yaw = 0.f)
{
    return Pose{Vec3{x, 0.f, 0.f}, Rot3{0.f, yaw, 0.f}, {}};
}

LitterPushMsg push(PlayerId sender, NetId id, std::uint32_t seq, float x, bool rest = false)
{
    return LitterPushMsg{sender, id, Vec3{x, 0.f, 0.f}, {}, seq, rest};
}

} // namespace

TEST(litter_push_streams_until_the_piece_rests)
{
    LitterPushes p;
    p.start(5, 10.0, at(0.f));
    CHECK(p.pushing(5));
    CHECK(!p.sample(5, 10.0, at(0.f), 2).has_value());
    const auto first = p.sample(5, 10.1, at(20.f), 2);
    CHECK(first.has_value());
    CHECK(first->channel == Channel::Unreliable);
    CHECK(!first->msg.rest);
    CHECK_EQ(first->msg.sender, PlayerId{2});
    CHECK_EQ(first->msg.id, NetId{5});
    CHECK(!p.sample(5, 10.15, at(25.f), 2).has_value()); // within the interval
    const auto second = p.sample(5, 10.25, at(30.f), 2);
    CHECK(second.has_value() && second->msg.seq > first->msg.seq);
    // Lying still but the game's physics may still be on: no rest before k_min_watch.
    CHECK(!p.sample(5, 11.0, at(30.f), 2).has_value());
    CHECK(p.pushing(5));
    const auto last = p.sample(5, 12.6, at(30.f), 2);
    CHECK(last.has_value() && last->msg.rest);
    CHECK(last->channel == Channel::Reliable);
    CHECK_NEAR(last->msg.pos.x, 30.f, 0.001f);
    CHECK(!p.pushing(5));
}

TEST(litter_push_that_moved_nothing_sends_nothing)
{
    LitterPushes p;
    p.start(5, 0.0, at(0.f));
    for (double t = 0.1; t < 3.0; t += 0.1)
    {
        CHECK(!p.sample(5, t, at(0.5f), 1).has_value());
    }
    CHECK(!p.pushing(5));
}

TEST(litter_push_again_restarts_the_wait)
{
    LitterPushes p;
    p.start(5, 0.0, at(0.f));
    CHECK(p.sample(5, 0.1, at(10.f), 1).has_value());
    p.start(5, 2.0, at(10.f));
    const auto mid = p.sample(5, 3.0, at(10.f), 1);
    CHECK(!mid.has_value() || !mid->msg.rest);
    CHECK(p.pushing(5));
    const auto last = p.sample(5, 4.6, at(10.f), 1);
    CHECK(last.has_value() && last->msg.rest);
}

TEST(litter_push_drops_old_and_repeated_poses)
{
    LitterPushes p;
    CHECK(p.take(push(2, 7, 5, 1.f), 0.0, true));
    CHECK(!p.take(push(2, 7, 5, 1.f), 0.05, true));
    CHECK(!p.take(push(2, 7, 4, 1.f), 0.1, true));
    CHECK(p.take(push(2, 7, 6, 2.f), 0.1, true));
    // Another piece from the same sender counts on its own.
    CHECK(p.take(push(2, 8, 1, 2.f), 0.1, true));
    p.forget_player(2);
    CHECK(p.take(push(2, 9, 1, 2.f), 0.2, true));
}

TEST(litter_push_host_keeps_its_own_physics)
{
    LitterPushes p;
    p.start(7, 0.0, at(0.f));
    CHECK(!p.take(push(2, 7, 1, 5.f), 0.1, true));
    CHECK(p.pushing(7));
}

TEST(litter_push_host_takes_one_stream_at_a_time)
{
    LitterPushes p;
    CHECK(p.take(push(2, 7, 1, 5.f), 0.0, true));
    CHECK(!p.take(push(3, 7, 1, 6.f), 0.2, true));
    CHECK(p.take(push(2, 7, 2, 7.f), 0.3, true));
    // Quiet for k_claim: the other player may take over.
    CHECK(p.take(push(3, 7, 2, 8.f), 0.9, true));
    // A rested stream lets the next one in at once.
    CHECK(p.take(push(3, 7, 3, 8.f, true), 1.0, true));
    CHECK(p.take(push(2, 7, 3, 9.f), 1.1, true));
}

TEST(litter_push_client_gives_its_own_up)
{
    LitterPushes p;
    p.start(7, 0.0, at(0.f));
    CHECK(p.take(push(1, 7, 1, 5.f), 0.1, false));
    CHECK(!p.pushing(7));
}

TEST(litter_push_glides_to_the_pose)
{
    LitterPushes p;
    p.glide(3, 1.0, at(0.f), at(30.f, 90.f));
    auto shown = p.shown(1.0 + LitterPushes::k_glide / 2.0);
    CHECK_EQ(shown.size(), std::size_t{1});
    CHECK_NEAR(shown.front().second.pos.x, 15.f, 0.01f);
    CHECK_NEAR(shown.front().second.rot.yaw, 45.f, 0.01f);
    shown = p.shown(2.0);
    CHECK_EQ(shown.size(), std::size_t{1});
    CHECK_NEAR(shown.front().second.pos.x, 30.f, 0.001f);
    CHECK(p.shown(2.1).empty());
    p.glide(3, 3.0, at(0.f), at(30.f));
    p.forget(3);
    CHECK(p.shown(3.05).empty());
}

TEST(litter_push_message_checks)
{
    CHECK(push(2, 7, 1, 0.f).valid());
    CHECK(!push(2, 0, 1, 0.f).valid());
    CHECK(!push(2, 7, 0, 0.f).valid());
    CHECK(!push(2, 7, 1, std::numeric_limits<float>::quiet_NaN()).valid());
    CHECK(!push(2, 7, 1, 3'000'000.f).valid());
    CHECK(direction_of<LitterPushMsg>() == Direction::Both);
    CHECK(type_of(Message{push(2, 7, 1, 0.f)}) == MsgType::LitterPush);
}
