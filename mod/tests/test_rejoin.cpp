#include "Check.h"
#include "core/session/RejoinRetry.h"
#include "core/session/RejoinTicket.h"
#include "core/session/Session.h"
#include "SessionLoopback.h"

#include <cstdint>
#include <string>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

std::uint64_t token_of(Node& client)
{
    const auto welcomed = events_of<ev::Welcomed>(client.events);
    return welcomed.empty() ? 0 : welcomed.back().rejoin_token;
}

PlayerId id_of(Node& client)
{
    return client.session.local_id();
}

std::size_t rejoin(Loopback& lb, std::string name, std::uint64_t token)
{
    return lb.connect(std::move(name), {}, SessionConfig{}.identity, {}, token);
}

} // namespace

TEST(rejoin_lost_drop_holds_the_slot)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    CHECK(token_of(lb.client(0)) != 0);
    CHECK(token_of(lb.client(0)) != token_of(lb.client(1)));
    clear_all(lb, 2);

    lb.lose(0);
    const auto left = events_of<ev::RemoteLeft>(lb.host().events);
    CHECK(left.size() == 1 && left[0].id == 2 && left[0].timed_out && left[0].held && left[0].name == "A");
    CHECK_EQ(lb.host().session.held_slots().slots().size(), std::size_t{1});
    const auto ended = events_of<ev::Ended>(lb.client(0).events);
    CHECK(ended.size() == 1 && ended[0].lost && should_rejoin(ended[0]));

    const std::size_t c = lb.connect("C");
    CHECK_EQ(id_of(lb.client(c)), PlayerId{4});
}

TEST(rejoin_same_token_gets_the_old_id_back)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    const std::uint64_t token = token_of(lb.client(0));
    lb.lose(0);
    lb.host().events.clear();

    const std::size_t again = rejoin(lb, "A", token);
    CHECK_EQ(id_of(lb.client(again)), PlayerId{2});
    CHECK_EQ(token_of(lb.client(again)), token);
    const auto joined = events_of<ev::RemoteJoined>(lb.host().events);
    CHECK(joined.size() == 1 && joined[0].rejoined && joined[0].player.id == 2);
    CHECK(lb.host().session.held_slots().slots().empty());
    CHECK(has_left(lb.host().events, 2) == false);
}

TEST(rejoin_slot_is_free_after_the_grace)
{
    Loopback lb;
    lb.connect("A");
    const std::uint64_t token = token_of(lb.client(0));
    lb.host().session.tick(10.0);
    lb.lose(0);
    lb.host().session.tick(10.0 + k_rejoin_grace + 1.0);
    CHECK(lb.host().session.held_slots().slots().empty());

    const std::size_t c = lb.connect("C");
    CHECK_EQ(id_of(lb.client(c)), PlayerId{2});
    const std::size_t late = rejoin(lb, "A", token);
    CHECK_EQ(id_of(lb.client(late)), PlayerId{3});
    CHECK(token_of(lb.client(late)) != token);
}

TEST(rejoin_goodbye_and_close_do_not_hold)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    lb.client(0).session.say_goodbye(LeaveReason::LeftWorld);
    lb.pump();
    lb.drop(1);
    CHECK(lb.host().session.held_slots().slots().empty());
    const auto left = events_of<ev::RemoteLeft>(lb.host().events);
    CHECK(left.size() == 2 && !left[0].held && !left[1].held);
    const std::size_t c = lb.connect("C");
    CHECK_EQ(id_of(lb.client(c)), PlayerId{2});
}

TEST(rejoin_kick_clears_the_slot)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    const std::uint64_t token = token_of(lb.client(0));
    CHECK(lb.host().session.kick(3));
    lb.pump();
    CHECK(lb.host().session.held_slots().slots().empty());

    lb.lose(0);
    CHECK_EQ(lb.host().session.held_slots().slots().size(), std::size_t{1});
    CHECK(lb.host().session.kick(2));
    CHECK(lb.host().session.held_slots().slots().empty());
    CHECK(!lb.host().session.kick(2));
    const std::size_t again = rejoin(lb, "A", token);
    CHECK(token_of(lb.client(again)) != token);
}

TEST(rejoin_wrong_token_gets_a_new_id)
{
    Loopback lb;
    lb.connect("A");
    const std::uint64_t token = token_of(lb.client(0));
    lb.lose(0);
    lb.host().events.clear();
    const std::size_t other = rejoin(lb, "Z", token + 1);
    CHECK_EQ(id_of(lb.client(other)), PlayerId{3});
    const auto joined = events_of<ev::RemoteJoined>(lb.host().events);
    CHECK(joined.size() == 1 && !joined[0].rejoined);
    CHECK_EQ(lb.host().session.held_slots().slots().size(), std::size_t{1});
}

TEST(rejoin_full_session_gives_up_the_oldest_slot)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    lb.connect("C");
    const std::uint64_t token_a = token_of(lb.client(0));
    const std::uint64_t token_b = token_of(lb.client(1));
    lb.host().session.tick(1.0);
    lb.lose(0);
    lb.host().session.tick(2.0);
    lb.lose(1);

    const std::size_t d = lb.connect("D");
    CHECK_EQ(id_of(lb.client(d)), PlayerId{2});
    const auto& held = lb.host().session.held_slots().slots();
    CHECK(held.size() == 1 && held[0].id == 3);
    const std::size_t b = rejoin(lb, "B", token_b);
    CHECK_EQ(id_of(lb.client(b)), PlayerId{3});
    const std::size_t a = rejoin(lb, "A", token_a);
    CHECK_EQ(lb.client(a).session.active(), false);
    CHECK(events_of<ev::Rejected>(lb.client(a).events).size() == 1);
}

TEST(rejoin_token_of_a_connection_still_open_replaces_it)
{
    Loopback lb;
    lb.connect("A");
    const std::uint64_t token = token_of(lb.client(0));
    lb.host().events.clear();
    const std::size_t again = rejoin(lb, "A", token);
    CHECK_EQ(id_of(lb.client(again)), PlayerId{2});
    CHECK(has_left(lb.host().events, 2));
    const auto joined = events_of<ev::RemoteJoined>(lb.host().events);
    CHECK(joined.size() == 1 && joined[0].rejoined);
    CHECK(lb.host().session.held_slots().slots().empty());
    CHECK_EQ(lb.host().session.players().size(), std::size_t{2});
}

TEST(rejoin_world_fetch_is_never_held)
{
    FakeTransport net;
    Session host(net, SessionConfig{Role::Host, "Host"});
    host.set_map("Station");
    host.handle({Kind::Connected, 5, {}});
    host.handle(
        {Kind::Received, 5,
         encode(HelloMsg{k_protocol_version, "A", "Menu_Map4", SessionConfig{}.identity, HelloPurpose::World})});
    host.handle({Kind::Disconnected, 5, {}, true});
    CHECK(host.held_slots().slots().empty());
    CHECK(events_of<ev::RemoteLeft>(host.take_events()).empty());
}

TEST(rejoin_client_sends_its_token_only_to_play)
{
    for (const bool fetch : {false, true})
    {
        FakeTransport net;
        SessionConfig config{Role::Client, "A"};
        config.fetch_world = fetch;
        config.rejoin_token = 77;
        Session client(net, config);
        client.handle({Kind::Connected, 1, {}});
        CHECK(net.sent.size() == 1);
        const auto msg = decode(net.sent[0].data);
        const auto* hello = msg ? std::get_if<HelloMsg>(&*msg) : nullptr;
        CHECK(hello != nullptr && hello->rejoin_token == (fetch ? 0u : 77u));
    }
}

TEST(rejoin_tokens_round_trip)
{
    HelloMsg hello{k_protocol_version,   "J", "M", GameIdentity{"0.1.0", 1, {}}, HelloPurpose::Play, "R",
                   0x0123456789abcdefull};
    const auto h = decode(encode(hello));
    CHECK(h && std::get_if<HelloMsg>(&*h) && std::get<HelloMsg>(*h).rejoin_token == 0x0123456789abcdefull);
    WelcomeMsg welcome{2, {PlayerInfo{1, "Host"}}, GameIdentity{"0.1.0", 7, {5}}, 0xfedcba9876543210ull};
    const auto w = decode(encode(welcome));
    CHECK(w && std::get_if<WelcomeMsg>(&*w) && std::get<WelcomeMsg>(*w).rejoin_token == 0xfedcba9876543210ull);
    Bytes cut = encode(welcome);
    cut.pop_back();
    CHECK(!decode(cut).has_value());
}

TEST(rejoin_ticket_round_trips_until_it_expires)
{
    const RejoinTicket t{0xabcdef0123456789ull, 1000, 109775240917, 76561198000000001ull, "10.0.0.5", "PUMPS42"};
    const auto back = parse_ticket(format_ticket(t), 999);
    CHECK(back.has_value());
    CHECK(back && back->token == t.token && back->expires == 1000 && back->lobby == t.lobby);
    CHECK(back && back->steam_id == t.steam_id && back->address == "10.0.0.5" && back->room == "PUMPS42");
    CHECK(parse_ticket(format_ticket(t), 1000).has_value());
    CHECK(!parse_ticket(format_ticket(t), 1001).has_value());
}

TEST(rejoin_ticket_rejects_bad_text)
{
    CHECK(!parse_ticket("", 0).has_value());
    CHECK(!parse_ticket("token=0\nexpires=50\n", 0).has_value());
    CHECK(!parse_ticket("token=12x\nexpires=50\n", 0).has_value());
    CHECK(!parse_ticket("token 12\nexpires=50\n", 0).has_value());
    const auto crlf = parse_ticket("token=12\r\nexpires=50\r\nroom=\r\nnew=1\r\n", 0);
    CHECK(crlf && crlf->token == 12 && crlf->room.empty() && crlf->address.empty());
}

TEST(rejoin_only_after_a_lost_connection)
{
    CHECK(should_rejoin(ev::Ended{"timed out", true, true, true}));
    CHECK(!should_rejoin(ev::Ended{"the host left", true, true, false}));
    CHECK(!should_rejoin(ev::Ended{"never welcomed", true, false, true}));
    CHECK(!should_rejoin(ev::Ended{"unreachable", false, false, true}));
}

TEST(rejoin_retry_waits_between_attempts_and_stops_at_the_grace)
{
    RejoinRetry retry;
    CHECK(!retry.due(0.0, true));
    retry.start(100.0);
    CHECK(!retry.due(1.0, false));
    CHECK(retry.due(2.0, true));
    CHECK(!retry.due(3.0, true));
    CHECK(!retry.due(2.0 + k_rejoin_retry_seconds - 0.1, true));
    CHECK(retry.due(2.0 + k_rejoin_retry_seconds, true));
    CHECK_EQ(retry.attempts(), 2);
    CHECK(!retry.expired(100.0));
    CHECK(retry.expired(100.5));
    CHECK(!retry.due(100.5, true));
    retry.stop();
    CHECK(!retry.active() && !retry.expired(200.0));
}
