#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/Session.h"
#include "core/session/WorldTransfer.h"
#include "LossyLoopback.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

// One delivery round is one frame of both games at 60 fps.
constexpr double k_frame = 1.0 / 60;
constexpr double k_eps = 1e-6;
// a few MB, so the transfer takes many trips through the sender's window
constexpr std::size_t k_big_save = 4u * 1024 * 1024 + 777;

struct Link
{
    int frames; // one-way lag
    std::uint32_t seed;

    double lag() const { return frames * k_frame; }
    double round_trip() const { return 2 * lag(); }
    // Reliable packets keep a fixed lag in LossModel, so the jitter only moves the player's poses.
    LossPolicy policy() const { return LossPolicy{seed, double(frames), frames / 2.0, 0.0, 0.0}; }
};

constexpr Link k_50ms{3, 1};
constexpr Link k_150ms{9, 2};
constexpr Link k_400ms{24, 3};
constexpr Link k_1s{60, 4}; // far worse than anyone plays on

Bytes save_of(std::size_t size, std::uint32_t seed)
{
    std::mt19937 rng(seed);
    Bytes b(size);
    for (auto& v : b)
    {
        v = static_cast<std::uint8_t>(rng());
    }
    return b;
}

// A host with one player, and a client fetching the save, over a lagged link. Each frame delivers what is
// due and then ticks the host, as the game does.
struct LagFetch
{
    explicit LagFetch(const Link& link) : link(link), lb(link.policy())
    {
        player = lb.connect("Player");
        fetcher = lb.open_fetch("Friend");
        CHECK(run_until([&] { return !events_of<ev::WorldRequested>(lb.host().events).empty(); }, 5.0));
        lb.host().events.clear();
    }

    Node& host() { return lb.host(); }
    Node& fetch() { return lb.client(fetcher); }
    PeerId peer() const { return Loopback::peer_of(fetcher); }
    double now() const { return lb.now() * k_frame; }

    void serve(const Bytes& save)
    {
        served_at = last_progress = now();
        host().session.serve_world(peer(), std::make_shared<const Bytes>(save), "AutoSave7_DM.sav");
    }

    void frame()
    {
        const auto pose = pose_at(static_cast<float>(lb.now()));
        host().session.send_local_pose(pose, now());
        lb.client(player).session.send_local_pose(pose, now());
        outgoing_chunks();
        lb.step();
        host().session.tick(now());
        for (const PeerId p : host().transport.disconnects)
        {
            if (p == peer() && !dropped_at)
            {
                dropped_at = now();
            }
        }
        host().collect();
        lb.client(player).collect();
        fetch().collect();
        progress();
    }

    template <class F> bool run_until(F done, double seconds)
    {
        const double end = now() + seconds;
        while (!done() && now() < end)
        {
            frame();
        }
        return done();
    }

    std::optional<ev::WorldReceived> received()
    {
        const auto got = events_of<ev::WorldReceived>(fetch().events);
        return got.empty() ? std::nullopt : std::optional(got.front());
    }

    Link link;
    LossyLoopback lb;
    std::size_t player{};
    std::size_t fetcher{};
    double served_at{};
    double last_progress{};
    double longest_gap{};        // between two arrivals of new save bytes
    std::uint32_t chunk_bytes{}; // save bytes the host has put on the wire
    std::uint32_t most_in_flight{};
    std::optional<double> dropped_at;
    bool host_quiet{}; // nothing more reaches the fetcher

  private:
    // what the host sends the fetcher this frame, before it goes on the wire
    void outgoing_chunks()
    {
        auto& sent = host().transport.sent;
        if (host_quiet)
        {
            std::erase_if(sent, [&](const Sent& s) { return s.peer == peer(); });
            return;
        }
        for (const auto& s : sent)
        {
            const auto msg = s.peer == peer() ? decode(s.data) : std::nullopt;
            if (const auto* chunk = msg ? std::get_if<WorldChunkMsg>(&*msg) : nullptr)
            {
                chunk_bytes += static_cast<std::uint32_t>(chunk->data.size());
            }
        }
    }

    // The client acks each chunk in the round it lands, and its acks go out in that same round.
    void progress()
    {
        if (received())
        {
            return; // the save was handed over, so world_received is no longer the count
        }
        const std::uint32_t got = fetch().session.world_received();
        most_in_flight = std::max(most_in_flight, chunk_bytes - got);
        if (got != m_last_received)
        {
            longest_gap = std::max(longest_gap, now() - last_progress);
            last_progress = now();
            m_last_received = got;
        }
    }

    std::uint32_t m_last_received{};
};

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
