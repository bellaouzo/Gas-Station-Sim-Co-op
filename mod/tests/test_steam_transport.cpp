#include "Check.h"
#include "net/SteamTransport.h"
#include "platform/steam/SteamCallbacks.h"
#include "platform/steam/SteamNetworking.h"

#include <chrono>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

using namespace gsscoop;
using core::Channel;
using core::TransportEvent;
using net::StatusChange;
using net::SteamTransport;
using platform::steam::ConnectionState;
using platform::steam::HSteamNetConnection;
using Kind = TransportEvent::Kind;

namespace
{

constexpr platform::steam::HSteamListenSocket k_socket = 7;
constexpr HSteamNetConnection k_client = 100;
constexpr HSteamNetConnection k_server = 50;

struct Close
{
    HSteamNetConnection conn;
    int reason;
    bool linger;
};

struct SentMessage
{
    HSteamNetConnection conn;
    std::vector<std::uint8_t> data;
    int flags;
};

class FakeNet final : public platform::SteamNetworking
{
  public:
    platform::steam::HSteamListenSocket listen_p2p(int, platform::StatusFn) override
    {
        return listen_ok ? k_socket : 0;
    }
    HSteamNetConnection connect_p2p(std::uint64_t steam_id, int, platform::StatusFn) override
    {
        connected_to = steam_id;
        return k_server;
    }
    platform::steam::HSteamNetPollGroup create_poll_group() override { return 9; }
    bool accept(HSteamNetConnection conn) override
    {
        accepted.push_back(conn);
        return true;
    }
    bool set_poll_group(HSteamNetConnection, platform::steam::HSteamNetPollGroup) override { return true; }
    bool send(HSteamNetConnection conn, const void* data, std::uint32_t size, int flags) override
    {
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        sent.push_back({conn, std::vector<std::uint8_t>(bytes, bytes + size), flags});
        return send_ok;
    }
    void flush(HSteamNetConnection conn) override { flushed.push_back(conn); }
    void close(HSteamNetConnection conn, int reason, const char*, bool linger) override
    {
        closes.push_back({conn, reason, linger});
    }
    void close_listen_socket(platform::steam::HSteamListenSocket) override { listen_closed = true; }
    void destroy_poll_group(platform::steam::HSteamNetPollGroup) override { group_destroyed = true; }
    void receive_on_poll_group(platform::steam::HSteamNetPollGroup, std::vector<platform::NetMessage>& out) override
    {
        for (auto& m : std::exchange(inbox, {}))
        {
            out.push_back(std::move(m));
        }
    }
    void receive_on_connection(HSteamNetConnection, std::vector<platform::NetMessage>& out) override
    {
        receive_on_poll_group(0, out);
    }
    std::optional<int> ping_ms(HSteamNetConnection) override { return 42; }
    void run_callbacks() override {}

    bool listen_ok = true;
    bool send_ok = true;
    std::uint64_t connected_to{};
    std::vector<HSteamNetConnection> accepted;
    std::vector<HSteamNetConnection> flushed;
    std::vector<Close> closes;
    std::vector<SentMessage> sent;
    std::vector<platform::NetMessage> inbox;
    bool listen_closed{};
    bool group_destroyed{};
};

StatusChange status(HSteamNetConnection conn, ConnectionState state, int end_reason = 0)
{
    return StatusChange{conn, conn == k_server ? 0 : k_socket, state, end_reason, ""};
}

void connect_client(SteamTransport& transport)
{
    transport.on_status_changed(status(k_client, ConnectionState::Connecting));
    transport.on_status_changed(status(k_client, ConnectionState::Connected));
}

} // namespace

TEST(steam_host_accepts_then_reports_connected)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    CHECK(transport.start_host(error));
    transport.on_status_changed(status(k_client, ConnectionState::Connecting));
    CHECK(net.accepted.size() == 1 && net.accepted[0] == k_client);
    CHECK(transport.poll().empty());

    transport.on_status_changed(status(k_client, ConnectionState::Connected));
    const auto events = transport.poll();
    CHECK(events.size() == 1 && events[0].kind == Kind::Connected && events[0].peer == k_client);
}

TEST(steam_host_ignores_connections_to_other_sockets)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_host(error);
    transport.on_status_changed(StatusChange{k_client, k_socket + 1, ConnectionState::Connecting, 0, ""});
    CHECK(net.accepted.empty());
}

TEST(steam_goodbye_close_is_not_lost)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_host(error);
    connect_client(transport);
    transport.poll();
    transport.on_status_changed(status(k_client, ConnectionState::ClosedByPeer, SteamTransport::k_goodbye));
    const auto events = transport.poll();
    CHECK(events.size() == 1 && events[0].kind == Kind::Disconnected && !events[0].lost);
    CHECK(!net.closes.empty() && net.closes.back().conn == k_client);
}

TEST(steam_other_closes_are_lost)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_host(error);
    connect_client(transport);
    transport.on_status_changed(status(k_client, ConnectionState::ClosedByPeer, 1000));
    auto events = transport.poll();
    CHECK(events.size() == 2 && events[1].kind == Kind::Disconnected && events[1].lost);

    connect_client(transport);
    transport.on_status_changed(status(k_client, ConnectionState::ProblemDetectedLocally, SteamTransport::k_goodbye));
    events = transport.poll();
    CHECK(events.size() == 2 && events[1].kind == Kind::Disconnected && events[1].lost);
}

TEST(steam_message_before_connected_status_promotes_peer)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_host(error);
    transport.on_status_changed(status(k_client, ConnectionState::Connecting));
    net.inbox.push_back({k_client, {1, 2, 3}});
    const auto events = transport.poll();
    CHECK(events.size() == 2);
    CHECK(events[0].kind == Kind::Connected && events[0].peer == k_client);
    CHECK(events[1].kind == Kind::Received && events[1].data == core::Bytes({1, 2, 3}));

    transport.on_status_changed(status(k_client, ConnectionState::Connected));
    CHECK(transport.poll().empty());
}

TEST(steam_messages_before_close_arrive_first)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_host(error);
    connect_client(transport);
    transport.poll();
    net.inbox.push_back({k_client, {9}});
    transport.on_status_changed(status(k_client, ConnectionState::ClosedByPeer, SteamTransport::k_goodbye));
    const auto events = transport.poll();
    CHECK(events.size() == 2 && events[0].kind == Kind::Received && events[1].kind == Kind::Disconnected);
}

TEST(steam_disconnect_flushes_and_says_goodbye)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_host(error);
    connect_client(transport);
    transport.poll();
    transport.send(k_client, {5}, Channel::Reliable);
    transport.disconnect(k_client);
    CHECK(net.flushed.size() == 1 && net.flushed[0] == k_client);
    CHECK(net.closes.size() == 1 && net.closes[0].reason == SteamTransport::k_goodbye && net.closes[0].linger);
    const auto events = transport.poll();
    CHECK(events.size() == 1 && events[0].kind == Kind::Disconnected && !events[0].lost);

    transport.send(k_client, {6}, Channel::Reliable);
    CHECK(net.sent.size() == 1);
}

TEST(steam_send_maps_channels_and_drops_unknown_peers)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_host(error);
    connect_client(transport);
    transport.send(k_client, {1}, Channel::Reliable);
    transport.send(k_client, {2}, Channel::Unreliable);
    transport.send(k_client + 1, {3}, Channel::Reliable);
    CHECK(net.sent.size() == 2);
    CHECK(net.sent[0].flags == platform::steam::k_send_reliable);
    CHECK(net.sent[1].flags == platform::steam::k_send_unreliable);
    CHECK(transport.round_trip_ms(k_client) == std::optional<int>(42));
    CHECK(!transport.round_trip_ms(k_client + 1));
}

TEST(steam_sends_are_flushed_once_at_the_next_poll)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_host(error);
    connect_client(transport);
    transport.poll();
    transport.send(k_client, {1}, Channel::Unreliable);
    transport.send(k_client, {2}, Channel::Unreliable);
    transport.send(k_client, {3}, Channel::Reliable);
    CHECK(net.flushed.empty());
    transport.poll();
    CHECK(net.flushed.size() == 1 && net.flushed[0] == k_client);
    transport.poll();
    CHECK(net.flushed.size() == 1);
}

TEST(steam_flush_sends_the_tick_at_once)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_host(error);
    connect_client(transport);
    transport.poll();
    transport.send(k_client, {1}, Channel::Unreliable);
    transport.flush();
    CHECK(net.flushed.size() == 1 && net.flushed[0] == k_client);
    transport.poll();
    CHECK(net.flushed.size() == 1);
}

TEST(steam_failed_reliable_send_drops_the_peer_at_the_next_poll)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::vector<std::string> warnings;
    transport.set_warn([&](const std::string& text) { warnings.push_back(text); });
    std::string error;
    transport.start_host(error);
    connect_client(transport);
    transport.poll();
    net.send_ok = false;
    transport.send(k_client, {1}, Channel::Unreliable);
    CHECK(transport.poll().empty());
    CHECK(warnings.empty());

    transport.send(k_client, {2}, Channel::Reliable);
    transport.send(k_client, {3}, Channel::Reliable);
    CHECK(warnings.size() == 1);
    CHECK(net.closes.empty()); // not from inside send()
    const auto events = transport.poll();
    CHECK(events.size() == 1 && events[0].kind == Kind::Disconnected && events[0].peer == k_client);
    CHECK(events[0].lost);
    CHECK(net.closes.size() == 1 && net.closes[0].reason == SteamTransport::k_send_failed);

    const std::size_t attempts = net.sent.size();
    transport.send(k_client, {4}, Channel::Reliable);
    CHECK(net.sent.size() == attempts);
    CHECK(transport.poll().empty());
}

TEST(steam_failed_send_then_remote_goodbye_reports_the_goodbye)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_client(76561198000000001ull, error);
    transport.on_status_changed(status(k_server, ConnectionState::Connected));
    transport.poll();
    net.send_ok = false;
    transport.send(k_server, {1}, Channel::Reliable);
    transport.on_status_changed(status(k_server, ConnectionState::ClosedByPeer, SteamTransport::k_goodbye));
    const auto events = transport.poll();
    CHECK(events.size() == 1 && events[0].kind == Kind::Disconnected && !events[0].lost);
}

TEST(steam_client_connect_timeout_is_lost)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    CHECK(transport.start_client(76561198000000001ull, error, std::chrono::milliseconds(0)));
    CHECK(net.connected_to == 76561198000000001ull);
    const auto events = transport.poll();
    CHECK(events.size() == 1 && events[0].kind == Kind::Disconnected && events[0].lost);
    CHECK(events[0].peer == k_server);
    CHECK(net.closes.size() == 1 && net.closes[0].conn == k_server);
}

TEST(steam_client_connects_and_host_says_goodbye)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_client(76561198000000001ull, error);
    transport.on_status_changed(status(k_server, ConnectionState::Connected));
    auto events = transport.poll();
    CHECK(events.size() == 1 && events[0].kind == Kind::Connected && events[0].peer == k_server);

    transport.on_status_changed(status(k_server, ConnectionState::ClosedByPeer, SteamTransport::k_goodbye));
    events = transport.poll();
    CHECK(events.size() == 1 && events[0].kind == Kind::Disconnected && !events[0].lost);
}

TEST(steam_client_refused_while_connecting_is_lost)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_client(76561198000000001ull, error);
    transport.on_status_changed(status(k_server, ConnectionState::ProblemDetectedLocally, 4001));
    const auto events = transport.poll();
    CHECK(events.size() == 1 && events[0].kind == Kind::Disconnected && events[0].lost);
}

TEST(steam_stop_closes_everything)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_host(error);
    connect_client(transport);
    transport.stop();
    CHECK(!transport.running());
    CHECK(net.closes.size() == 1 && net.closes[0].reason == SteamTransport::k_goodbye);
    CHECK(net.listen_closed && net.group_destroyed);
    CHECK(transport.poll().empty());
}

TEST(steam_stop_sends_what_was_queued_before_closing)
{
    FakeNet net;
    SteamTransport transport(net, nullptr);
    std::string error;
    transport.start_client(76561198000000001ull, error);
    transport.on_status_changed(status(k_server, ConnectionState::Connected));
    transport.poll();
    transport.send(k_server, core::Bytes{6, 3}, Channel::Reliable);
    transport.stop();
    CHECK(net.sent.size() == 1 && net.sent[0].conn == k_server);
    CHECK(net.flushed.size() == 1 && net.flushed[0] == k_server);
    CHECK(net.closes.size() == 1 && net.closes[0].reason == SteamTransport::k_goodbye && net.closes[0].linger);
}

TEST(steam_start_failures)
{
    FakeNet net;
    net.listen_ok = false;
    SteamTransport transport(net, nullptr);
    std::string error;
    CHECK(!transport.start_host(error) && !error.empty() && !transport.running());
    error.clear();
    CHECK(!transport.start_client(0, error) && !error.empty());
}

TEST(steam_status_change_from_callback_struct)
{
    platform::steam::ConnectionStatusChanged raw{};
    raw.conn = k_client;
    raw.info.listen_socket = k_socket;
    raw.info.state = ConnectionState::ClosedByPeer;
    raw.info.end_reason = SteamTransport::k_goodbye;
    std::memcpy(raw.info.end_debug, "bye", 4);
    const StatusChange change = StatusChange::from(raw);
    CHECK(change.conn == k_client && change.listen_socket == k_socket);
    CHECK(change.state == ConnectionState::ClosedByPeer && change.end_reason == SteamTransport::k_goodbye);
    CHECK(change.debug == "bye");
}

TEST(steam_status_reaches_transport_through_callbacks)
{
    FakeNet net;
    platform::SteamCallbacks callbacks;
    SteamTransport transport(net, &callbacks);
    std::string error;
    transport.start_host(error);
    platform::steam::ConnectionStatusChanged raw{};
    raw.conn = k_client;
    raw.info.listen_socket = k_socket;
    raw.info.state = ConnectionState::Connecting;
    platform::SteamCallbacks::status_hook()(&raw);
    transport.poll();
    CHECK(net.accepted.size() == 1);

    raw.info.state = ConnectionState::Connected;
    callbacks.enqueue(raw.k_callback_id, 0, false, &raw, sizeof(raw));
    const auto events = transport.poll();
    CHECK(events.size() == 1 && events[0].kind == Kind::Connected);
}
