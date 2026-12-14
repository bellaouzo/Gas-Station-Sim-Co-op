#pragma once
// A host with one player, and a client fetching the save, over a lagged link. The fetching client runs
// core::FetchTimers the way WorldJoin does.
#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/FetchTimers.h"
#include "core/session/Session.h"
#include "LossyLoopback.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace gsscoop::test
{

// One delivery round is one frame of both games at 60 fps.
inline constexpr double k_frame = 1.0 / 60;
inline constexpr double k_eps = 1e-6;
// a few MB, so the transfer takes many trips through the sender's window
inline constexpr std::size_t k_big_save = 4u * 1024 * 1024 + 777;
// the transports' connect timeouts
inline constexpr double k_steam_connect = 15.0;
inline constexpr double k_enet_connect = 5.0;

struct Link
{
    int frames; // one-way lag
    std::uint32_t seed;

    double lag() const { return frames * k_frame; }
    double round_trip() const { return 2 * lag(); }
    // Reliable packets keep a fixed lag in LossModel, so the jitter only moves the player's poses.
    LossPolicy policy() const { return LossPolicy{seed, double(frames), frames / 2.0, 0.0, 0.0}; }
};

inline constexpr Link k_50ms{3, 1};
inline constexpr Link k_150ms{9, 2};
inline constexpr Link k_400ms{24, 3};
inline constexpr Link k_1s{60, 4}; // far worse than anyone plays on

inline Bytes save_of(std::size_t size, std::uint32_t seed)
{
    std::mt19937 rng(seed);
    Bytes b(size);
    for (auto& v : b)
    {
        v = static_cast<std::uint8_t>(rng());
    }
    return b;
}

// Each frame delivers what is due and then ticks the host, as the game does.
struct LagFetch
{
    explicit LagFetch(const Link& link, double connect_timeout = k_steam_connect) : link(link), lb(link.policy())
    {
        player = lb.connect("Player");
        opened_at = now();
        timers.start(opened_at, connect_timeout);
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

    // the host's intro notice, as SaveShare repeats it
    void hold(std::uint16_t seconds) { host().session.hold_world(peer(), WorldWaitReason::Intro, seconds); }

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
        run_timers();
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
    double opened_at{}; // the fetch's connect, where the host's clock and the client's timers start
    double served_at{};
    double last_progress{};
    double longest_gap{};        // between two arrivals of new save bytes
    std::uint32_t chunk_bytes{}; // save bytes the host has put on the wire
    std::uint32_t most_in_flight{};
    std::optional<double> dropped_at;
    bool host_quiet{}; // nothing more reaches the fetcher

    FetchTimers timers;
    std::optional<FetchTimers::GiveUp> gave_up;
    double gave_up_at{};
    std::optional<double> first_wait_at; // when intro notices landed
    double last_wait_at{};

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
        const std::uint32_t got = fetch().session.world_received();
        most_in_flight = std::max(most_in_flight, chunk_bytes - got);
        if (got != m_last_received)
        {
            longest_gap = std::max(longest_gap, now() - last_progress);
            last_progress = now();
            m_last_received = got;
        }
    }

    // WorldJoin stops asking once the save is in
    void run_timers()
    {
        auto& events = fetch().events;
        for (; m_seen < events.size(); ++m_seen)
        {
            const auto* wait = std::get_if<ev::WorldWait>(&events[m_seen]);
            if (wait && wait->reason == WorldWaitReason::Intro)
            {
                first_wait_at = first_wait_at.value_or(now());
                last_wait_at = now();
                timers.on_intro_wait(wait->seconds, now());
            }
        }
        if (gave_up || received())
        {
            return;
        }
        const auto why = timers.tick(now(), fetch().session.world_received(), fetch().session.world_size());
        if (why != FetchTimers::GiveUp::No)
        {
            gave_up = why;
            gave_up_at = now();
        }
    }

    std::uint32_t m_last_received{};
    std::size_t m_seen{};
};

} // namespace gsscoop::test
