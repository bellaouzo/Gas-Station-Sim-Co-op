#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/Session.h"
#include "core/session/SessionPump.h"
#include "core/Version.h"
#include "SessionLoopback.h"

#include <string>
#include <variant>
#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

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
