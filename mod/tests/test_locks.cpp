#include "Check.h"
#include "StubTransport.h"

#include "core/sync/LockTable.h"
#include "core/protocol/Protocol.h"
#include "core/session/Session.h"
#include "core/Version.h"

#include <vector>

using namespace gsscoop::core;

namespace
{

class NullTransport final : public gsscoop::test::StubTransport
{
  public:
    void send(PeerId, Bytes, Channel) override {}
    void disconnect(PeerId) override {}
};

TransportEvent received(PeerId peer, const Message& msg)
{
    return TransportEvent{TransportEvent::Kind::Received, peer, encode(msg)};
}

} // namespace

TEST(locks_first_claim_wins)
{
    LockTable t;
    CHECK(t.claim(5, 1));
    CHECK(t.claim(5, 1));   // already theirs
    CHECK(!t.claim(5, 2));  // someone else holds it
    CHECK_EQ(t.holder(5), PlayerId{1});
    CHECK(t.blocked_for(5, 2));
    CHECK(!t.blocked_for(5, 1));
    CHECK(!t.blocked_for(6, 2));
    CHECK(!t.claim(k_no_entity, 1));
}

TEST(locks_only_the_holder_releases)
{
    LockTable t;
    t.claim(5, 1);
    CHECK(!t.release(5, 2));
    CHECK(t.release(5, 1));
    CHECK(!t.release(5, 1));
    CHECK(t.claim(5, 2));
}

// Two players start on station 5 within one round trip. The host grants the first claim; the loser
// learns the winner from LockState and must stop, and its own release later must not free the winner.
TEST(locks_race_loser_sees_the_winner)
{
    LockTable host;
    LockTable loser_view;
    CHECK(host.claim(5, 1));
    CHECK(!host.claim(5, 2));
    loser_view.set(5, host.holder(5));
    CHECK(loser_view.blocked_for(5, 2));
    CHECK(!host.release(5, 2));
    CHECK_EQ(host.holder(5), PlayerId{1});
    CHECK(host.release(5, 1));
    CHECK(host.claim(5, 2));
}

TEST(locks_leaving_player_frees_everything)
{
    LockTable t;
    t.claim(5, 2);
    t.claim(6, 1);
    t.claim(7, 2);
    CHECK_EQ(t.release_all(2), (std::vector<NetId>{5, 7}));
    CHECK_EQ(t.held().size(), std::size_t{1});
    t.set(6, k_no_player);
    CHECK(t.held().empty());
}

TEST(locks_messages_roundtrip_and_route)
{
    const auto s = decode(encode(LockStateMsg{9, 2}));
    CHECK(s && std::get<LockStateMsg>(*s).station == 9 && std::get<LockStateMsg>(*s).holder == 2);
    CHECK(!decode(encode(LockClaimMsg{k_no_entity})).has_value());

    NullTransport net;
    Session host(net, SessionConfig{Role::Host, "Host"});
    host.set_map("DemoMapka");
    host.handle(TransportEvent{TransportEvent::Kind::Connected, 11, {}});
    host.handle(received(11, HelloMsg{k_protocol_version, "Bob", "DemoMapka", SessionConfig{}.identity}));
    host.take_events();
    host.handle(received(11, LockClaimMsg{9}));
    host.handle(received(11, LockReleaseMsg{9}));
    const auto events = host.take_events();
    CHECK_EQ(events.size(), std::size_t{2});
    const auto* claim = std::get_if<ev::Received>(&events[0]);
    CHECK(claim && claim->from == 2 && std::get<LockClaimMsg>(claim->msg).station == 9);
    const auto* release = std::get_if<ev::Received>(&events[1]);
    CHECK(release && std::holds_alternative<LockReleaseMsg>(release->msg));
}
