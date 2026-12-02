#include "Check.h"

#include "core/MoneySync.h"
#include "core/Protocol.h"
#include "core/Session.h"
#include "core/Version.h"

#include <cmath>
#include <limits>
#include <vector>

using namespace gsscoop::core;

namespace
{

class SinkTransport final : public Transport
{
  public:
    void send(PeerId peer, Bytes data, Channel) override { sent.push_back({peer, std::move(data)}); }
    void disconnect(PeerId) override {}
    std::vector<TransportEvent> poll() override { return {}; }
    void stop() override {}
    bool running() const override { return true; }
    std::optional<int> round_trip_ms(PeerId) const override { return std::nullopt; }

    struct Sent
    {
        PeerId peer;
        Bytes data;
    };
    std::vector<Sent> sent;
};

TransportEvent connected(PeerId peer)
{
    return TransportEvent{TransportEvent::Kind::Connected, peer, {}};
}

TransportEvent received(PeerId peer, const Message& msg)
{
    return TransportEvent{TransportEvent::Kind::Received, peer, encode(msg)};
}

} // namespace

TEST(money_sync_first_reading_is_the_baseline)
{
    MoneySync s;
    CHECK(!s.observe(100.f).has_value());
    CHECK(!s.observe(100.f).has_value());
    CHECK(!s.observe(100.004f).has_value());  // float noise
    const auto d = s.observe(133.74f);
    CHECK(d.has_value());
    CHECK_NEAR(*d, 33.74f, 0.001);
    CHECK(!s.observe(133.74f).has_value());
}

TEST(money_sync_mod_changes_are_not_reported)
{
    MoneySync s;
    s.observe(50.f);
    s.set_known(80.f);  // the mod applied a host balance
    CHECK(!s.observe(80.f).has_value());
    const auto d = s.observe(70.f);
    CHECK(d.has_value());
    CHECK_NEAR(*d, -10.f, 0.001);
    s.reset();
    CHECK(!s.observe(5.f).has_value());
}

TEST(money_plausible_delta_rejects_noise_and_garbage)
{
    CHECK(plausible_money_delta(33.74f));
    CHECK(plausible_money_delta(-1200.f));
    CHECK(!plausible_money_delta(0.f));
    CHECK(!plausible_money_delta(1e9f));
    CHECK(!plausible_money_delta(std::numeric_limits<float>::quiet_NaN()));
    CHECK(!plausible_money_delta(std::numeric_limits<float>::infinity()));
}

TEST(money_messages_roundtrip_and_reject_non_finite)
{
    const auto s = decode(encode(MoneyStateMsg{1234.5f}));
    CHECK(s && std::get<MoneyStateMsg>(*s).balance == 1234.5f);
    const auto d = decode(encode(MoneyDeltaMsg{-12.25f}));
    CHECK(d && std::get<MoneyDeltaMsg>(*d).delta == -12.25f);
    CHECK(!decode(encode(MoneyDeltaMsg{std::numeric_limits<float>::infinity()})).has_value());
}

TEST(money_session_routes_delta_to_host_and_state_to_client)
{
    SinkTransport host_net;
    Session host(host_net, SessionConfig{Role::Host, "Host"});
    host.set_map("DemoMapka");
    host.handle(connected(11));
    host.handle(received(11, MoneyDeltaMsg{5.f}));  // before Hello: dropped
    CHECK(host.take_events().empty());
    host.handle(received(11, HelloMsg{k_protocol_version, "Bob", "DemoMapka"}));
    host.take_events();
    host.handle(received(11, MoneyDeltaMsg{33.74f}));
    const auto host_events = host.take_events();
    CHECK_EQ(host_events.size(), std::size_t{1});
    const auto* delta = std::get_if<ev::MoneyDelta>(&host_events[0]);
    CHECK(delta && delta->from == 2 && delta->delta == 33.74f);

    SinkTransport client_net;
    Session client(client_net, SessionConfig{Role::Client, "Bob"});
    client.handle(connected(1));
    client.send_to_host(MoneyDeltaMsg{1.f});  // before Welcome: not sent
    CHECK_EQ(client_net.sent.size(), std::size_t{1});  // the Hello
    client.handle(received(1, WelcomeMsg{2, {PlayerInfo{1, "Host"}}}));
    client.take_events();
    client.send_to_host(MoneyDeltaMsg{2.f});
    CHECK_EQ(client_net.sent.size(), std::size_t{2});
    client.handle(received(1, MoneyStateMsg{500.f}));
    const auto client_events = client.take_events();
    CHECK_EQ(client_events.size(), std::size_t{1});
    CHECK(std::holds_alternative<ev::MoneyState>(client_events[0]));
}
