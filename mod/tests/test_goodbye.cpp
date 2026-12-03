#include "Check.h"
#include "SessionLoopback.h"

#include "core/session/Session.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

std::size_t goodbyes_to(const FakeTransport& t, PeerId peer)
{
    return static_cast<std::size_t>(std::count_if(t.sent.begin(), t.sent.end(), [&](const Sent& s) {
        const auto msg = decode(s.data);
        return s.peer == peer && s.channel == Channel::Reliable && msg && std::holds_alternative<GoodbyeMsg>(*msg);
    }));
}

} // namespace

TEST(goodbye_from_host_ends_every_client_with_its_reason)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    clear_all(lb, 2);

    lb.host().session.say_goodbye(LeaveReason::LeftWorld);
    lb.pump();
    for (std::size_t i = 0; i < 2; ++i)
    {
        Node& c = lb.client(i);
        const auto ended = events_of<ev::Ended>(c.events);
        CHECK(ended.size() == 1 && ended[0].reason == "the host left the game");
        CHECK(ended.size() == 1 && ended[0].reached_host && ended[0].was_joined);
        CHECK(has_left(c.events, k_host_player));
        CHECK(!c.session.active());
    }
    const auto left = events_of<ev::RemoteLeft>(lb.client(0).events);
    CHECK(left.size() == 2 && !left[0].timed_out && !left[1].timed_out);
}

TEST(goodbye_then_close_raises_one_end)
{
    Loopback lb;
    lb.connect("A");
    clear_all(lb, 1);
    lb.host().session.say_goodbye(LeaveReason::Quit);
    lb.pump();
    lb.drop(0);  // the host's transport closing right after
    Node& a = lb.client(0);
    const auto ended = events_of<ev::Ended>(a.events);
    CHECK(ended.size() == 1 && ended[0].reason == "the host closed the game");
    a.session.handle({Kind::Disconnected, k_host_peer, {}, true});
    a.collect();
    CHECK_EQ(events_of<ev::Ended>(a.events).size(), std::size_t{1});
}

TEST(goodbye_reaches_a_client_still_fetching_the_world)
{
    FakeTransport net;
    SessionConfig config{Role::Client, "A"};
    config.fetch_world = true;
    Session client(net, config);
    client.handle({Kind::Connected, 7, {}});
    client.handle({Kind::Received, 7, encode(GoodbyeMsg{LeaveReason::Stopped})});
    const auto ended = events_of<ev::Ended>(client.take_events());
    CHECK(ended.size() == 1 && ended[0].reason == "the host stopped hosting");
    CHECK(ended.size() == 1 && ended[0].reached_host && !ended[0].was_joined);
}

TEST(goodbye_from_client_frees_its_slot_at_once)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    clear_all(lb, 2);

    lb.client(0).session.say_goodbye(LeaveReason::Quit);
    lb.pump();
    const auto left = events_of<ev::RemoteLeft>(lb.host().events);
    CHECK(left.size() == 1 && left[0].id == 2 && !left[0].timed_out);
    CHECK(has_left(lb.client(1).events, 2));
    CHECK_EQ(lb.host().session.remote_count(), std::size_t{1});
    CHECK(events_of<ev::Ended>(lb.client(1).events).empty());
}

TEST(goodbye_goes_to_every_connection)
{
    FakeTransport net;
    Session host(net, SessionConfig{Role::Host, "Host"});
    host.set_map("Station");
    host.handle({Kind::Connected, 10, {}});
    host.handle({Kind::Received, 10, encode(HelloMsg{k_protocol_version, "A", "Station", SessionConfig{}.identity})});
    host.handle({Kind::Connected, 11, {}});  // no Hello yet
    net.sent.clear();
    host.say_goodbye(LeaveReason::Stopped);
    CHECK_EQ(goodbyes_to(net, 10), std::size_t{1});
    CHECK_EQ(goodbyes_to(net, 11), std::size_t{1});
}

TEST(goodbye_from_client_is_sent_once_and_not_after_the_end)
{
    FakeTransport net;
    Session client(net, SessionConfig{Role::Client, "A"});
    client.say_goodbye(LeaveReason::Stopped);  // not connected yet
    CHECK(net.sent.empty());
    client.handle({Kind::Connected, 7, {}});
    net.sent.clear();
    client.say_goodbye(LeaveReason::Stopped);
    CHECK_EQ(goodbyes_to(net, 7), std::size_t{1});
    net.sent.clear();
    client.handle({Kind::Disconnected, 7, {}});
    client.say_goodbye(LeaveReason::Stopped);
    CHECK(net.sent.empty());
}
