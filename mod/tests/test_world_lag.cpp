#include "Check.h"
#include "core/session/Session.h"
#include "core/session/WorldTransfer.h"
#include "LagFetch.h"

#include <cstdint>
#include <string>
#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

void check_arrived(LagFetch& f, const Bytes& save)
{
    const auto got = f.received();
    CHECK(got.has_value());
    if (got)
    {
        CHECK(got->data == save);
        CHECK_EQ(crc32(got->data), crc32(save));
        CHECK_EQ(got->file, std::string("AutoSave7_DM.sav"));
        CHECK_EQ(got->map, std::string("Station"));
    }
    CHECK(!f.fetch().session.active());
    CHECK(events_of<ev::Ended>(f.fetch().events).empty());
    // the count stays once the save has been handed over
    CHECK_EQ(f.fetch().session.world_received(), static_cast<std::uint32_t>(save.size()));
    CHECK_EQ(f.fetch().session.world_size(), static_cast<std::uint32_t>(save.size()));
}

// the player in the same session is never disturbed by the fetch
void check_player_stayed(LagFetch& f)
{
    CHECK_EQ(f.host().session.players().size(), std::size_t{2});
    CHECK(events_of<ev::RemoteLeft>(f.host().events).empty());
    CHECK(events_of<ev::Ended>(f.lb.client(f.player).events).empty());
    CHECK(!events_of<ev::RemoteTransform>(f.lb.client(f.player).events).empty());
}

} // namespace

TEST(world_lag_transfer_completes_and_matches)
{
    for (const Link& link : {k_50ms, k_150ms, k_400ms, k_1s})
    {
        LagFetch f(link);
        const Bytes save = save_of(k_big_save, link.seed);
        f.serve(save);
        CHECK(f.run_until([&] { return f.received().has_value(); }, 120.0));
        const double took = f.now() - f.served_at;
        check_arrived(f, save);
        check_player_stayed(f);
        CHECK(!f.dropped_at.has_value());

        // the window bounds what is unacknowledged, so the save takes one round trip per window
        const double windows = double(save.size()) / k_world_window;
        const double trip = link.round_trip() + 3 * k_frame;
        CHECK(f.most_in_flight <= k_world_window);
        CHECK(took >= (windows - 1) * link.round_trip());
        CHECK(took <= (windows + 2) * trip);
        // the client's own stall clock sees new bytes at least every round trip
        CHECK(f.longest_gap <= trip + k_eps);
        CHECK(f.longest_gap < k_world_stall_timeout / 4);
    }
}

TEST(world_lag_stall_drops_a_client_that_stops_acknowledging)
{
    for (const Link& link : {k_50ms, k_400ms})
    {
        LagFetch f(link);
        f.serve(save_of(k_big_save, link.seed));
        CHECK(f.run_until([&] { return f.fetch().session.world_received() >= 1024 * 1024; }, 60.0));
        // its last acks are still on the wire, so the clock starts when they land
        const double expected = f.last_progress + link.lag() + k_world_stall_timeout;
        f.lb.silence(f.fetcher + 1);
        CHECK(f.run_until([&] { return f.dropped_at.has_value(); }, 60.0));
        if (f.dropped_at)
        {
            CHECK(*f.dropped_at >= expected - k_eps);
            CHECK(*f.dropped_at <= expected + 2 * k_frame + k_eps);
        }
        f.frame(); // the disconnect reaches the client
        CHECK(!f.received().has_value());
        CHECK_EQ(events_of<ev::Ended>(f.fetch().events).size(), std::size_t{1});
        CHECK(f.fetch().session.world_received() < f.fetch().session.world_size());
        check_player_stayed(f);
    }
}

TEST(world_lag_client_sees_a_quiet_host_stop_and_then_the_drop)
{
    for (const Link& link : {k_50ms, k_400ms})
    {
        LagFetch f(link);
        f.serve(save_of(k_big_save, link.seed));
        CHECK(f.run_until([&] { return f.fetch().session.world_received() >= 1024 * 1024; }, 60.0));
        f.host_quiet = true;
        const double quiet_at = f.now();
        CHECK(f.run_until([&] { return f.dropped_at.has_value(); }, 60.0));
        // bytes already on the wire land within one lag; after that the client's progress stops
        CHECK(f.last_progress <= quiet_at + link.lag() + k_frame + k_eps);
        if (f.dropped_at)
        {
            const double since = *f.dropped_at - f.last_progress;
            CHECK(since > k_world_stall_timeout - k_eps);
            CHECK(since <= k_world_stall_timeout + link.lag() + 3 * k_frame + k_eps);
        }
        f.frame();
        CHECK(!f.received().has_value());
        CHECK_EQ(events_of<ev::Ended>(f.fetch().events).size(), std::size_t{1});
        check_player_stayed(f);
    }
}

TEST(world_lag_wait_for_the_intro_then_the_transfer)
{
    LagFetch f(k_400ms);
    // the host repeats its notice every 5 s for 45 s, well past the stall timeout
    const double start = f.now();
    std::vector<double> sent_at;
    for (int left = 45; left >= 0; left -= 5)
    {
        sent_at.push_back(f.now());
        f.host().session.hold_world(f.peer(), WorldWaitReason::Intro, static_cast<std::uint16_t>(left));
        f.run_until([] { return false; }, 5.0);
    }
    CHECK(!f.dropped_at.has_value());
    const auto waits = events_of<ev::WorldWait>(f.fetch().events);
    CHECK_EQ(waits.size(), sent_at.size());
    if (!waits.empty())
    {
        CHECK(waits.front().reason == WorldWaitReason::Intro);
        CHECK_EQ(waits.front().seconds, static_cast<std::uint16_t>(45));
        CHECK_EQ(waits.back().seconds, static_cast<std::uint16_t>(0));
        CHECK_EQ(waits.front().map, std::string("Station"));
    }
    CHECK_EQ(f.fetch().session.world_size(), std::uint32_t{0});
    CHECK(f.now() - start > 2 * k_world_stall_timeout);

    const Bytes save = save_of(k_big_save, 77);
    f.serve(save);
    CHECK(f.run_until([&] { return f.received().has_value(); }, 120.0));
    check_arrived(f, save);
    check_player_stayed(f);
    CHECK(!f.dropped_at.has_value());
    CHECK_EQ(events_of<ev::WorldWait>(f.fetch().events).size(), sent_at.size());
}

TEST(world_lag_host_save_time_does_not_count_against_the_transfer)
{
    for (const Link& link : {k_400ms, k_1s})
    {
        LagFetch f(link);
        // The host's clock started at the connect. It serves just inside the stall timeout and the first
        // ack is a round trip away, so only a clock that starts again at the serve lets it through.
        f.run_until([&] { return f.now() >= f.opened_at + k_world_stall_timeout - link.lag() / 2; }, 30.0);
        const Bytes save = save_of(k_big_save, link.seed);
        f.serve(save);
        CHECK(f.run_until([&] { return f.received().has_value(); }, 120.0));
        check_arrived(f, save);
        check_player_stayed(f);
        CHECK(!f.dropped_at.has_value());
        CHECK(!f.gave_up.has_value());
    }
}
