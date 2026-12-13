#include "Check.h"
#include "core/session/Session.h"
#include "core/session/SessionPump.h"
#include "core/Version.h"
#include "SessionLoopback.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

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
    CHECK_EQ(joined.size(), std::size_t{2}); // host + Alice
    CHECK(joined.size() == 2 && joined[0].player.id == 1 && joined[1].player.id == 2);
    joined = take_of<ev::RemoteJoined>(lb.client(a)); // Alice hears about Bob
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
    CHECK_EQ(events_of<ev::Ended>(lb.client(a).events).size(), std::size_t{1}); // host dropped us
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

TEST(session_broadcast_except_skips_the_sender)
{
    Loopback lb;
    for (const char* name : {"A", "B", "C"})
    {
        lb.connect(name);
    }
    clear_all(lb, 3);

    lb.host().session.broadcast_except(2, ItemTransformsMsg{2, 1, 1.0, {ItemPose{7, {}, {}}}}, Channel::Unreliable);
    const auto& sent = lb.host().transport.sent;
    CHECK_EQ(sent.size(), std::size_t{2});
    for (const auto& s : sent)
    {
        CHECK(s.peer != Loopback::peer_of(0));
        CHECK_EQ(s.channel, Channel::Unreliable);
    }
    lb.pump();
    CHECK(received_of<ItemTransformsMsg>(lb.client(0).events).empty());
    for (const std::size_t i : {std::size_t{1}, std::size_t{2}})
    {
        const auto got = received_of<ItemTransformsMsg>(lb.client(i).events);
        CHECK(got.size() == 1 && got[0].msg.sender == 2 && got[0].msg.poses.size() == 1);
    }
}

TEST(session_has_clients_counts_only_welcomed_players)
{
    Loopback lb;
    CHECK(!lb.host().session.has_clients());
    lb.host().session.handle({Kind::Connected, 77, {}});
    CHECK(!lb.host().session.has_clients());
    lb.connect("A");
    CHECK(lb.host().session.has_clients());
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

    const PlayerTransform spoof{k_host_player, 7, 3.0, pose_at(5.0f)}; // A (id 2) claims to be the host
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

    lb.drop(1); // B (id 3) leaves
    CHECK(has_left(lb.host().events, 3));
    CHECK_EQ(events_of<ev::RemoteLeft>(lb.host().events).size(), std::size_t{1});
    CHECK(has_left(lb.client(0).events, 3));
    CHECK(has_left(lb.client(2).events, 3));
    CHECK_EQ(lb.host().session.remote_count(), std::size_t{2});
    CHECK_EQ(lb.client(0).session.remote_count(), std::size_t{2}); // host + C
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
    CHECK(ended.size() == 1 && ended[0].reason == "the host left the game" && ended[0].reached_host);
    CHECK(ended.size() == 1 && ended[0].was_joined);
    CHECK(has_left(a.events, k_host_player));
    CHECK(has_left(a.events, 3));
    CHECK_EQ(events_of<ev::RemoteLeft>(a.events).size(), std::size_t{2});
    CHECK(!a.session.active());
    CHECK_EQ(a.session.remote_count(), std::size_t{0});
}

TEST(session_reports_a_cut_short_message_once_per_type)
{
    Loopback lb;
    lb.connect("A");
    clear_all(lb, 1);
    WarehouseContentsMsg big;
    for (int i = 0; i < 300; ++i)
    {
        big.items.push_back(ShelfItem{"item" + std::to_string(i), 1});
    }
    lb.host().session.broadcast(big);
    lb.host().session.broadcast(big);
    lb.host().session.broadcast(WarehouseContentsMsg{{ShelfItem{"small", 1}}});
    lb.host().collect();
    const auto cut = events_of<ev::Truncated>(lb.host().events);
    CHECK_EQ(cut.size(), std::size_t{1});
    CHECK(cut.size() == 1 && cut[0].type == MsgType::WarehouseContents);
}

TEST(session_client_unreachable_host_ends)
{
    FakeTransport transport;
    Session client(transport, SessionConfig{Role::Client, "A"});
    client.handle({Kind::Disconnected, 9, {}}); // connect failed before Connected
    const auto ended = events_of<ev::Ended>(client.take_events());
    CHECK(ended.size() == 1 && ended[0].reason == "could not reach the host" && !ended[0].reached_host);
    CHECK(ended.size() == 1 && !ended[0].was_joined);
}

TEST(session_client_unknown_host_name_says_so)
{
    FakeTransport transport;
    Session client(transport, SessionConfig{Role::Client, "A"});
    client.handle({Kind::Disconnected, 9, {}, true, "could not find host 'nowhere'"});
    const auto ended = events_of<ev::Ended>(client.take_events());
    CHECK(ended.size() == 1 && ended[0].reason == "could not find host 'nowhere'" && !ended[0].reached_host);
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
    CHECK_EQ(client_transport.sent.size(), std::size_t{1}); // only the Hello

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

TEST(session_client_drops_transforms_of_players_that_left)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    lb.drop(1); // B (id 3) leaves; its last relayed pose arrives after the PlayerLeft
    clear_all(lb, 2);

    const PlayerTransform from_b{3, 9, 1.0, pose_at(3.0f)};
    lb.client(0).session.handle({Kind::Received, k_host_peer, encode(TransformMsg{from_b})});
    lb.client(0).collect();
    CHECK(events_of<ev::RemoteTransform>(lb.client(0).events).empty());

    const PlayerTransform from_host{k_host_player, 9, 1.0, pose_at(1.0f)};
    lb.client(0).session.handle({Kind::Received, k_host_peer, encode(TransformMsg{from_host})});
    lb.client(0).collect();
    CHECK_EQ(events_of<ev::RemoteTransform>(lb.client(0).events).size(), std::size_t{1});
}

TEST(session_has_player_follows_joins_and_leaves)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    CHECK(lb.client(0).session.has_player(k_host_player));
    CHECK(lb.client(0).session.has_player(2)); // itself
    CHECK(lb.client(0).session.has_player(3));
    CHECK(lb.host().session.has_player(3));
    CHECK(!lb.host().session.has_player(k_no_player));
    lb.drop(1);
    CHECK(!lb.client(0).session.has_player(3));
    CHECK(!lb.host().session.has_player(3));
    CHECK(lb.host().session.has_player(2));
}

namespace
{

TransportEvent hello_from(PeerId peer, const char* name)
{
    return {Kind::Received, peer, encode(HelloMsg{k_protocol_version, name, "Station", SessionConfig{}.identity})};
}

template <class T> std::size_t count_sent(const FakeTransport& t, PeerId peer)
{
    std::size_t n = 0;
    for (const auto& s : t.sent)
    {
        const auto msg = decode(s.data);
        n += (s.peer == peer && msg && std::holds_alternative<T>(*msg)) ? 1 : 0;
    }
    return n;
}

} // namespace

TEST(session_pump_applies_events_before_the_next_transport_event)
{
    FakeTransport net;
    Session host(net, SessionConfig{Role::Host, "Host"});
    host.set_map("Station");
    host.handle({Kind::Connected, 10, {}});
    host.handle(hello_from(10, "A"));
    host.take_events();
    net.sent.clear();

    // A's shelf change and B's Hello arrive in one poll; the change's broadcast must not reach B,
    // which gets its state from the join snapshot instead.
    std::vector<TransportEvent> batch{{Kind::Received, 10, encode(ShelfDeltaMsg{5, "/Game/Item.Item_C", 1})},
                                      {Kind::Connected, 11, {}},
                                      hello_from(11, "B")};
    const bool alive = pump_session(host, batch, [&](const SessionEvent& e) {
        if (std::holds_alternative<ev::Received>(e))
        {
            host.broadcast(ShelfStockMsg{5, "/Game/Item.Item_C", 4});
        }
        else if (const auto* j = std::get_if<ev::RemoteJoined>(&e))
        {
            host.send_to_player(j->player.id, MoneyStateMsg{1.f});
        }
        return true;
    });
    CHECK(alive);
    CHECK_EQ(count_sent<ShelfStockMsg>(net, 10), std::size_t{1});
    CHECK_EQ(count_sent<ShelfStockMsg>(net, 11), std::size_t{0});
    CHECK_EQ(count_sent<MoneyStateMsg>(net, 11), std::size_t{1});
}

TEST(session_pump_sends_one_snapshot_per_joiner_when_an_id_is_reused)
{
    FakeTransport net;
    Session host(net, SessionConfig{Role::Host, "Host"});
    host.set_map("Station");
    std::vector<TransportEvent> batch{{Kind::Connected, 10, {}},
                                      hello_from(10, "A"),
                                      {Kind::Disconnected, 10, {}},
                                      {Kind::Connected, 11, {}},
                                      hello_from(11, "B")};
    pump_session(host, batch, [&](const SessionEvent& e) {
        if (const auto* j = std::get_if<ev::RemoteJoined>(&e))
        {
            host.send_to_player(j->player.id, MoneyStateMsg{1.f});
        }
        return true;
    });
    CHECK_EQ(count_sent<MoneyStateMsg>(net, 10), std::size_t{1});
    CHECK_EQ(count_sent<MoneyStateMsg>(net, 11), std::size_t{1});
}

TEST(session_pump_stops_when_apply_ends_the_session)
{
    FakeTransport net;
    Session host(net, SessionConfig{Role::Host, "Host"});
    host.set_map("Station");
    int applied = 0;
    std::vector<TransportEvent> batch{
        {Kind::Connected, 10, {}}, hello_from(10, "A"), {Kind::Connected, 11, {}}, hello_from(11, "B")};
    const bool alive = pump_session(host, batch, [&](const SessionEvent&) { return ++applied < 1; });
    CHECK(!alive);
    CHECK_EQ(applied, 1);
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
