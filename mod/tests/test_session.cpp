#include "Check.h"

#include "core/Session.h"
#include "core/Version.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace gsscoop::core;

namespace
{

using Kind = TransportEvent::Kind;

struct Sent
{
    PeerId peer;
    Bytes data;
    Channel channel;
};

class FakeTransport final : public Transport
{
  public:
    void send(PeerId peer, Bytes data, Channel channel) override { sent.push_back({peer, std::move(data), channel}); }
    void disconnect(PeerId peer) override { disconnects.push_back(peer); }
    std::vector<TransportEvent> poll() override { return {}; }
    void stop() override {}
    bool running() const override { return true; }
    std::optional<int> round_trip_ms(PeerId) const override { return std::nullopt; }

    std::vector<Sent> sent;
    std::vector<PeerId> disconnects;
};

struct Node
{
    Node(Role role, std::string name, std::string map) : session(transport, SessionConfig{role, std::move(name)})
    {
        session.set_map(std::move(map));
    }

    void collect()
    {
        for (auto& e : session.take_events())
        {
            events.push_back(std::move(e));
        }
    }

    FakeTransport transport;
    Session session;
    std::vector<SessionEvent> events;
};

constexpr PeerId k_host_peer = 1;     // how every client's transport names the host
constexpr PeerId k_first_peer = 100;  // clients are 100, 101, ... on the host side

// Host and N client Sessions wired together in memory.
class Loopback
{
  public:
    explicit Loopback(std::string map = "Station") : m_map(std::move(map)), m_host(Role::Host, "Host", m_map) {}

    Node& host() { return m_host; }
    Node& client(std::size_t i) { return *m_clients[i]; }
    static PeerId peer_of(std::size_t i) { return k_first_peer + static_cast<PeerId>(i); }

    std::size_t connect(std::string name, std::string map = {})
    {
        m_clients.push_back(std::make_unique<Node>(Role::Client, std::move(name), map.empty() ? m_map : map));
        m_open.push_back(true);
        const std::size_t i = m_clients.size() - 1;
        m_host.session.handle({Kind::Connected, peer_of(i), {}});
        client(i).session.handle({Kind::Connected, k_host_peer, {}});
        pump();
        return i;
    }

    void drop(std::size_t i)
    {
        drop_quiet(i);
        pump();
    }

    void pump()
    {
        while (deliver_round())
        {
        }
        m_host.collect();
        for (auto& c : m_clients)
        {
            c->collect();
        }
    }

  private:
    std::vector<std::size_t> take_drops()
    {
        std::vector<std::size_t> drops;
        for (const PeerId p : std::exchange(m_host.transport.disconnects, {}))
        {
            drops.push_back(p - k_first_peer);
        }
        for (std::size_t i = 0; i < m_clients.size(); ++i)
        {
            if (!std::exchange(client(i).transport.disconnects, {}).empty())
            {
                drops.push_back(i);
            }
        }
        return drops;
    }

    bool deliver_round()
    {
        // Like disconnect_later, a disconnect only lands after the sends queued before it.
        const std::vector<std::size_t> drops = take_drops();
        bool moved = !drops.empty();
        for (auto& s : std::exchange(m_host.transport.sent, {}))
        {
            const std::size_t i = s.peer - k_first_peer;
            CHECK(i < m_clients.size());
            if (i < m_clients.size() && m_open[i])
            {
                client(i).session.handle({Kind::Received, k_host_peer, std::move(s.data)});
                moved = true;
            }
        }
        for (std::size_t i = 0; i < m_clients.size(); ++i)
        {
            for (auto& s : std::exchange(client(i).transport.sent, {}))
            {
                CHECK_EQ(s.peer, k_host_peer);
                if (m_open[i])
                {
                    m_host.session.handle({Kind::Received, peer_of(i), std::move(s.data)});
                    moved = true;
                }
            }
        }
        for (const std::size_t i : drops)
        {
            drop_quiet(i);
        }
        return moved;
    }

    void drop_quiet(std::size_t i)
    {
        if (i < m_open.size() && m_open[i])
        {
            m_open[i] = false;
            m_host.session.handle({Kind::Disconnected, peer_of(i), {}});
            client(i).session.handle({Kind::Disconnected, k_host_peer, {}});
        }
    }

    std::string m_map;
    Node m_host;
    std::vector<std::unique_ptr<Node>> m_clients;
    std::vector<bool> m_open;
};

template <class T> std::vector<T> events_of(const std::vector<SessionEvent>& events)
{
    std::vector<T> out;
    for (const auto& e : events)
    {
        if (const auto* t = std::get_if<T>(&e))
        {
            out.push_back(*t);
        }
    }
    return out;
}

template <class T> std::vector<T> take_of(Node& node)
{
    auto out = events_of<T>(node.events);
    node.events.clear();
    return out;
}

bool has_left(const std::vector<SessionEvent>& events, PlayerId id)
{
    const auto left = events_of<ev::RemoteLeft>(events);
    return std::any_of(left.begin(), left.end(), [&](const ev::RemoteLeft& e) { return e.id == id; });
}

Pose pose_at(float x)
{
    return Pose{{x, 2.0f, 3.0f}, {0.0f, 90.0f, 0.0f}, {}};
}

void clear_all(Loopback& lb, std::size_t clients)
{
    lb.host().events.clear();
    for (std::size_t i = 0; i < clients; ++i)
    {
        lb.client(i).events.clear();
    }
}

} // namespace

TEST(session_happy_path_handshake)
{
    Loopback lb;
    const auto a = lb.connect("Alice");
    CHECK(lb.client(a).session.active());
    CHECK_EQ(lb.client(a).session.local_id(), 2);
    auto welcomed = events_of<ev::Welcomed>(lb.client(a).events);
    CHECK(welcomed.size() == 1 && welcomed[0].your_id == 2);
    auto joined = events_of<ev::RemoteJoined>(lb.client(a).events);
    CHECK(joined.size() == 1 && joined[0].player.id == k_host_player && joined[0].player.name == "Host");
    auto host_joined = take_of<ev::RemoteJoined>(lb.host());
    CHECK(host_joined.size() == 1 && host_joined[0].player.id == 2 && host_joined[0].player.name == "Alice");
    lb.client(a).events.clear();

    const auto b = lb.connect("Bob");
    CHECK_EQ(lb.client(b).session.local_id(), 3);
    joined = events_of<ev::RemoteJoined>(lb.client(b).events);
    CHECK_EQ(joined.size(), std::size_t{2});  // host + Alice
    CHECK(joined.size() == 2 && joined[0].player.id == 1 && joined[1].player.id == 2);
    joined = take_of<ev::RemoteJoined>(lb.client(a));  // Alice hears about Bob
    CHECK(joined.size() == 1 && joined[0].player.id == 3 && joined[0].player.name == "Bob");
    CHECK_EQ(lb.host().session.remote_count(), std::size_t{2});
    CHECK_EQ(lb.client(a).session.remote_count(), std::size_t{2});
    CHECK(events_of<ev::Ended>(lb.client(a).events).empty());
}

TEST(session_version_mismatch_rejects_and_disconnects)
{
    FakeTransport transport;
    Session host(transport, SessionConfig{Role::Host, "Host"});
    host.set_map("Station");
    host.handle({Kind::Connected, 50, {}});
    host.handle({Kind::Received, 50, encode(HelloMsg{k_protocol_version + 1, "Old", "Station"})});

    CHECK_EQ(transport.sent.size(), std::size_t{1});
    if (!transport.sent.empty())
    {
        CHECK_EQ(transport.sent[0].peer, 50u);
        CHECK_EQ(transport.sent[0].channel, Channel::Reliable);
        const auto msg = decode(transport.sent[0].data);
        const auto* reject = msg ? std::get_if<RejectMsg>(&*msg) : nullptr;
        CHECK(reject != nullptr && reject->reason == RejectReason::Version && !reject->message.empty());
    }
    CHECK_EQ(transport.disconnects, std::vector<PeerId>{50});
    CHECK(events_of<ev::RemoteJoined>(host.take_events()).empty());
}

TEST(session_map_mismatch_rejected)
{
    Loopback lb("Station");
    const auto a = lb.connect("Alice", "OtherMap");
    const auto rejected = events_of<ev::Rejected>(lb.client(a).events);
    CHECK(rejected.size() == 1 && rejected[0].reason == RejectReason::MapMismatch);
    CHECK(!lb.client(a).session.active());
    CHECK_EQ(events_of<ev::Ended>(lb.client(a).events).size(), std::size_t{1});  // host dropped us
    CHECK(events_of<ev::Welcomed>(lb.client(a).events).empty());
    CHECK(events_of<ev::RemoteJoined>(lb.host().events).empty());
    CHECK_EQ(lb.host().session.remote_count(), std::size_t{0});
}

TEST(session_full_session_rejected)
{
    Loopback lb;
    for (int i = 1; i < k_max_players; ++i)
    {
        const auto c = lb.connect("P" + std::to_string(i));
        CHECK(lb.client(c).session.active());
    }
    const auto extra = lb.connect("Late");
    const auto rejected = events_of<ev::Rejected>(lb.client(extra).events);
    CHECK(rejected.size() == 1 && rejected[0].reason == RejectReason::Full);
    CHECK(!lb.client(extra).session.active());
    CHECK_EQ(lb.host().session.remote_count(), static_cast<std::size_t>(k_max_players - 1));
    CHECK(events_of<ev::RemoteJoined>(lb.client(0).events).size() == static_cast<std::size_t>(k_max_players - 1));
}

TEST(session_host_relays_transform_to_others_only)
{
    Loopback lb;
    for (const char* name : {"A", "B", "C"})
    {
        lb.connect(name);
    }
    clear_all(lb, 3);

    lb.client(0).session.send_local_pose(pose_at(42.0f), 1.0);
    auto from_a = std::exchange(lb.client(0).transport.sent, {});
    CHECK_EQ(from_a.size(), std::size_t{1});
    CHECK(!from_a.empty() && from_a[0].channel == Channel::Unreliable);
    for (auto& s : from_a)
    {
        lb.host().session.handle({Kind::Received, Loopback::peer_of(0), std::move(s.data)});
    }
    const auto& relayed = lb.host().transport.sent;
    CHECK_EQ(relayed.size(), std::size_t{2});
    for (const auto& s : relayed)
    {
        CHECK(s.peer != Loopback::peer_of(0));
        CHECK_EQ(s.channel, Channel::Unreliable);
    }
    lb.pump();

    const auto at_host = events_of<ev::RemoteTransform>(lb.host().events);
    CHECK(at_host.size() == 1 && at_host[0].transform.id == 2 && at_host[0].transform.pose.pos.x == 42.0f);
    for (const std::size_t i : {std::size_t{1}, std::size_t{2}})
    {
        const auto got = events_of<ev::RemoteTransform>(lb.client(i).events);
        CHECK(got.size() == 1 && got[0].transform.id == 2 && got[0].transform.seq == 1);
    }
    CHECK(events_of<ev::RemoteTransform>(lb.client(0).events).empty());
}

TEST(session_host_pose_reaches_all_clients)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    clear_all(lb, 2);
    lb.host().session.send_local_pose(pose_at(1.0f), 2.0);
    lb.pump();
    for (const std::size_t i : {std::size_t{0}, std::size_t{1}})
    {
        const auto got = events_of<ev::RemoteTransform>(lb.client(i).events);
        CHECK(got.size() == 1 && got[0].transform.id == k_host_player);
    }
}

TEST(session_host_overwrites_spoofed_id)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    clear_all(lb, 2);

    const PlayerTransform spoof{k_host_player, 7, 3.0, pose_at(5.0f)};  // A (id 2) claims to be the host
    lb.host().session.handle({Kind::Received, Loopback::peer_of(0), encode(TransformMsg{spoof})});
    CHECK_EQ(lb.host().transport.sent.size(), std::size_t{1});
    if (!lb.host().transport.sent.empty())
    {
        const auto msg = decode(lb.host().transport.sent[0].data);
        const auto* t = msg ? std::get_if<TransformMsg>(&*msg) : nullptr;
        CHECK(t != nullptr && t->transform.id == 2);
    }
    lb.pump();
    const auto at_host = events_of<ev::RemoteTransform>(lb.host().events);
    CHECK(at_host.size() == 1 && at_host[0].transform.id == 2);
    const auto at_b = events_of<ev::RemoteTransform>(lb.client(1).events);
    CHECK(at_b.size() == 1 && at_b[0].transform.id == 2);
}

TEST(session_client_disconnect_notifies_everyone)
{
    Loopback lb;
    for (const char* name : {"A", "B", "C"})
    {
        lb.connect(name);
    }
    clear_all(lb, 3);

    lb.drop(1);  // B (id 3) leaves
    CHECK(has_left(lb.host().events, 3));
    CHECK_EQ(events_of<ev::RemoteLeft>(lb.host().events).size(), std::size_t{1});
    CHECK(has_left(lb.client(0).events, 3));
    CHECK(has_left(lb.client(2).events, 3));
    CHECK_EQ(lb.host().session.remote_count(), std::size_t{2});
    CHECK_EQ(lb.client(0).session.remote_count(), std::size_t{2});  // host + C
    CHECK_EQ(events_of<ev::Ended>(lb.client(1).events).size(), std::size_t{1});
    CHECK(events_of<ev::Ended>(lb.client(0).events).empty());
}

TEST(session_client_losing_host_ends_session)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    clear_all(lb, 2);

    Node& a = lb.client(0);
    a.session.handle({Kind::Disconnected, k_host_peer, {}});
    a.collect();
    const auto ended = events_of<ev::Ended>(a.events);
    CHECK(ended.size() == 1 && ended[0].reason == "the host closed the session" && ended[0].reached_host);
    CHECK(has_left(a.events, k_host_player));
    CHECK(has_left(a.events, 3));
    CHECK_EQ(events_of<ev::RemoteLeft>(a.events).size(), std::size_t{2});
    CHECK(!a.session.active());
    CHECK_EQ(a.session.remote_count(), std::size_t{0});
}

TEST(session_client_unreachable_host_ends)
{
    FakeTransport transport;
    Session client(transport, SessionConfig{Role::Client, "A"});
    client.handle({Kind::Disconnected, 9, {}});  // connect failed before Connected
    const auto ended = events_of<ev::Ended>(client.take_events());
    CHECK(ended.size() == 1 && ended[0].reason == "could not reach host" && !ended[0].reached_host);
}

TEST(session_client_host_timeout_says_so)
{
    Loopback lb;
    lb.connect("A");
    clear_all(lb, 1);
    Node& a = lb.client(0);
    a.session.handle({Kind::Disconnected, k_host_peer, {}, true});
    a.collect();
    const auto ended = events_of<ev::Ended>(a.events);
    CHECK(ended.size() == 1 && ended[0].reached_host);
    CHECK(ended.size() == 1 && ended[0].reason.find("timed out") != std::string::npos);
}

TEST(session_host_marks_timed_out_client)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    clear_all(lb, 2);
    lb.host().session.handle({Kind::Disconnected, Loopback::peer_of(0), {}, true});
    lb.host().session.handle({Kind::Disconnected, Loopback::peer_of(1), {}, false});
    lb.host().collect();
    const auto left = events_of<ev::RemoteLeft>(lb.host().events);
    CHECK_EQ(left.size(), std::size_t{2});
    CHECK(left.size() == 2 && left[0].timed_out && !left[1].timed_out);
}

TEST(session_transforms_before_welcome_ignored)
{
    // client that's connected but not welcomed yet
    FakeTransport client_transport;
    Session client(client_transport, SessionConfig{Role::Client, "A"});
    client.handle({Kind::Connected, k_host_peer, {}});
    client.handle({Kind::Received, k_host_peer, encode(TransformMsg{PlayerTransform{1, 1, 0.0, pose_at(1.0f)}})});
    CHECK(events_of<ev::RemoteTransform>(client.take_events()).empty());
    client.send_local_pose(pose_at(1.0f), 0.0);
    CHECK_EQ(client_transport.sent.size(), std::size_t{1});  // only the Hello

    // host with a connected peer that never said Hello
    Loopback lb;
    lb.connect("A");
    clear_all(lb, 1);
    lb.host().session.handle({Kind::Connected, 77, {}});
    lb.host().session.handle({Kind::Received, 77, encode(TransformMsg{PlayerTransform{3, 1, 0.0, pose_at(2.0f)}})});
    CHECK(lb.host().transport.sent.empty());
    lb.host().collect();
    CHECK(events_of<ev::RemoteTransform>(lb.host().events).empty());
}

TEST(session_malformed_packet_ignored)
{
    Loopback lb;
    lb.connect("A");
    clear_all(lb, 1);
    lb.host().session.handle({Kind::Received, Loopback::peer_of(0), Bytes{0xFF, 1, 2}});
    lb.client(0).session.handle({Kind::Received, k_host_peer, Bytes{}});
    lb.pump();
    CHECK(lb.host().events.empty());
    CHECK(lb.client(0).events.empty());
    CHECK(lb.client(0).session.active());
}
