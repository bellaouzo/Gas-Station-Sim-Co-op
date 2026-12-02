#include "Check.h"

#include "core/LockTable.h"
#include "core/Protocol.h"
#include "core/Session.h"
#include "core/Version.h"

#include <vector>

using namespace gsscoop::core;

namespace
{

class NullTransport final : public Transport
{
  public:
    void send(PeerId, Bytes, Channel) override {}
    void disconnect(PeerId) override {}
    std::vector<TransportEvent> poll() override { return {}; }
    void stop() override {}
    bool running() const override { return true; }
    std::optional<int> round_trip_ms(PeerId) const override { return std::nullopt; }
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
    host.handle(received(11, HelloMsg{k_protocol_version, "Bob", "DemoMapka"}));
    host.take_events();
    host.handle(received(11, LockClaimMsg{9}));
    host.handle(received(11, LockReleaseMsg{9}));
    const auto events = host.take_events();
    CHECK_EQ(events.size(), std::size_t{2});
    const auto* claim = std::get_if<ev::LockClaim>(&events[0]);
    CHECK(claim && claim->from == 2 && claim->station == 9);
    CHECK(std::holds_alternative<ev::LockRelease>(events[1]));
}
