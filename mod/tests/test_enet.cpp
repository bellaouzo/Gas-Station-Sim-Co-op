#include "Check.h"

#include "net/EnetTransport.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <string>
#include <thread>
#include <vector>

using gsscoop::net::EnetTransport;
using namespace gsscoop::core;

namespace
{

using Clock = std::chrono::steady_clock;
using Kind = TransportEvent::Kind;
constexpr auto k_max_wait = std::chrono::seconds(3);

struct Side
{
    EnetTransport transport;
    std::vector<TransportEvent> log;
};

bool pump_until(Side& a, Side& b, const std::function<bool()>& pred)
{
    const auto deadline = Clock::now() + k_max_wait;
    while (true)
    {
        for (Side* side : {&a, &b})
        {
            for (auto& e : side->transport.poll())
            {
                side->log.push_back(std::move(e));
            }
        }
        if (pred())
        {
            return true;
        }
        if (Clock::now() >= deadline)
        {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

const TransportEvent* find(const std::vector<TransportEvent>& log, Kind kind)
{
    const auto it = std::find_if(log.begin(), log.end(), [&](const TransportEvent& e) { return e.kind == kind; });
    return it == log.end() ? nullptr : &*it;
}

bool has(const std::vector<TransportEvent>& log, Kind kind, PeerId peer, const Bytes& data = {})
{
    return std::any_of(log.begin(), log.end(),
                       [&](const TransportEvent& e) { return e.kind == kind && e.peer == peer && e.data == data; });
}

std::uint16_t start_on_free_port(EnetTransport& transport)
{
    const auto seed = static_cast<unsigned>(Clock::now().time_since_epoch().count() / 1000);
    for (unsigned attempt = 0; attempt < 8; ++attempt)
    {
        const auto port = static_cast<std::uint16_t>(40000 + (seed + attempt * 997) % 20000);
        std::string error;
        if (transport.start_host(port, 4, error))
        {
            return port;
        }
    }
    return 0;
}

bool connect_pair(Side& host, Side& client, PeerId& client_on_host, PeerId& host_on_client)
{
    const std::uint16_t port = start_on_free_port(host.transport);
    CHECK(port != 0);
    if (port == 0)
    {
        return false;
    }
    std::string error;
    const bool started = client.transport.start_client("127.0.0.1", port, error);
    CHECK(started);
    CHECK(error.empty());
    const bool connected = pump_until(host, client, [&] {
        return find(host.log, Kind::Connected) != nullptr && find(client.log, Kind::Connected) != nullptr;
    });
    CHECK(connected);
    if (!started || !connected)
    {
        return false;
    }
    client_on_host = find(host.log, Kind::Connected)->peer;
    host_on_client = find(client.log, Kind::Connected)->peer;
    CHECK(client_on_host != 0);
    CHECK(host_on_client != 0);
    return true;
}

} // namespace

TEST(enet_loopback_exchange_and_disconnect)
{
    Side host;
    Side client;
    PeerId client_id{};
    PeerId host_id{};
    if (!connect_pair(host, client, client_id, host_id))
    {
        return;
    }
    CHECK(host.transport.running());
    CHECK(client.transport.running());

    const Bytes rel_up{1, 2, 3};
    const Bytes unrel_up{4, 5};
    const Bytes rel_down(3000, 0x5A);  // bigger than one MTU, so it gets fragmented
    const Bytes unrel_down{7, 8, 9, 10};
    client.transport.send(host_id, rel_up, Channel::Reliable);
    client.transport.send(host_id, unrel_up, Channel::Unreliable);
    host.transport.send(client_id, rel_down, Channel::Reliable);
    host.transport.send(client_id, unrel_down, Channel::Unreliable);
    CHECK(pump_until(host, client, [&] {
        return has(host.log, Kind::Received, client_id, rel_up) && has(host.log, Kind::Received, client_id, unrel_up) &&
               has(client.log, Kind::Received, host_id, rel_down) &&
               has(client.log, Kind::Received, host_id, unrel_down);
    }));

    client.transport.disconnect(host_id);
    CHECK(pump_until(host, client, [&] {
        return has(host.log, Kind::Disconnected, client_id) && has(client.log, Kind::Disconnected, host_id);
    }));
    // a goodbye, not a timeout, on both sides
    CHECK(!find(host.log, Kind::Disconnected)->lost);
    CHECK(!find(client.log, Kind::Disconnected)->lost);

    client.transport.stop();
    host.transport.stop();
    host.transport.stop();  // idempotent
    CHECK(!host.transport.running());
    CHECK(!client.transport.running());
}

TEST(enet_host_disconnect_flushes_queued_packet)
{
    // Session::reject sends and disconnects right away, the Reject still has to arrive.
    Side host;
    Side client;
    PeerId client_id{};
    PeerId host_id{};
    if (!connect_pair(host, client, client_id, host_id))
    {
        return;
    }
    const Bytes reject{3, 1, 0};
    host.transport.send(client_id, reject, Channel::Reliable);
    host.transport.disconnect(client_id);
    CHECK(pump_until(host, client, [&] { return has(client.log, Kind::Disconnected, host_id); }));
    CHECK(has(client.log, Kind::Received, host_id, reject));
}

TEST(enet_oversized_packet_is_dropped_and_connection_survives)
{
    Side host;
    Side client;
    PeerId client_id{};
    PeerId host_id{};
    if (!connect_pair(host, client, client_id, host_id))
    {
        return;
    }
    const Bytes too_big(EnetTransport::k_max_packet_size + 1, 0x11);
    const Bytes largest(EnetTransport::k_max_packet_size, 0x22);
    const Bytes after{4, 2};
    host.transport.send(client_id, too_big, Channel::Reliable);
    host.transport.send(client_id, largest, Channel::Reliable);
    host.transport.send(client_id, after, Channel::Reliable);
    CHECK(pump_until(host, client, [&] { return has(client.log, Kind::Received, host_id, after); }));
    CHECK(has(client.log, Kind::Received, host_id, largest));
    CHECK(!has(client.log, Kind::Received, host_id, too_big));
    CHECK(find(client.log, Kind::Disconnected) == nullptr);
    CHECK(find(host.log, Kind::Disconnected) == nullptr);
}

TEST(enet_round_trip_known_after_connect)
{
    Side host;
    Side client;
    PeerId client_id{};
    PeerId host_id{};
    if (!connect_pair(host, client, client_id, host_id))
    {
        return;
    }
    CHECK(pump_until(host, client, [&] {
        return host.transport.round_trip_ms(client_id).has_value() &&
               client.transport.round_trip_ms(host_id).has_value();
    }));
    const auto rtt = host.transport.round_trip_ms(client_id);
    CHECK(rtt.has_value() && *rtt >= 0 && *rtt < 500);
    CHECK(!host.transport.round_trip_ms(client_id + 1000).has_value());

    client.transport.disconnect(host_id);
    CHECK(pump_until(host, client, [&] { return has(host.log, Kind::Disconnected, client_id); }));
    CHECK(pump_until(host, client, [&] { return !host.transport.round_trip_ms(client_id).has_value(); }));
    client.transport.stop();
    CHECK(!client.transport.round_trip_ms(host_id).has_value());
}

TEST(enet_stop_disconnects_peers_gracefully)
{
    Side host;
    Side client;
    PeerId client_id{};
    PeerId host_id{};
    if (!connect_pair(host, client, client_id, host_id))
    {
        return;
    }
    const auto before = Clock::now();
    host.transport.stop();
    CHECK(Clock::now() - before < std::chrono::milliseconds(1000));
    // A graceful disconnect arrives within the RTT; an ENet timeout would take well over 3 s.
    CHECK(pump_until(host, client, [&] { return has(client.log, Kind::Disconnected, host_id); }));
    CHECK(!find(client.log, Kind::Disconnected)->lost);
}

TEST(enet_stop_delivers_what_was_sent_just_before)
{
    // The host's goodbye is sent right before stop(), and has to arrive ahead of the disconnect.
    Side host;
    Side client;
    PeerId client_id{};
    PeerId host_id{};
    if (!connect_pair(host, client, client_id, host_id))
    {
        return;
    }
    const Bytes goodbye{6, 2};
    host.transport.send(client_id, goodbye, Channel::Reliable);
    host.transport.stop();
    CHECK(pump_until(host, client, [&] { return has(client.log, Kind::Disconnected, host_id); }));
    CHECK(has(client.log, Kind::Received, host_id, goodbye));
    const auto received = std::find_if(client.log.begin(), client.log.end(),
                                       [](const TransportEvent& e) { return e.kind == Kind::Received; });
    const auto gone = std::find_if(client.log.begin(), client.log.end(),
                                   [](const TransportEvent& e) { return e.kind == Kind::Disconnected; });
    CHECK(received < gone);
}

TEST(enet_unreachable_host_gives_up_at_the_deadline)
{
    // Find a free port, then close it so nothing answers there.
    std::uint16_t port = 0;
    {
        EnetTransport probe;
        port = start_on_free_port(probe);
    }
    CHECK(port != 0);
    if (port == 0)
    {
        return;
    }
    Side client;
    Side idle;
    std::string error;
    const auto before = Clock::now();
    CHECK(client.transport.start_client("127.0.0.1", port, error, std::chrono::milliseconds(300)));
    CHECK(pump_until(client, idle, [&] { return find(client.log, Kind::Disconnected) != nullptr; }));
    CHECK(Clock::now() - before < std::chrono::milliseconds(2000));
    const TransportEvent* gone = find(client.log, Kind::Disconnected);
    CHECK(gone != nullptr && gone->lost);
    CHECK(find(client.log, Kind::Connected) == nullptr);
    client.transport.stop();
}

TEST(enet_client_looks_up_a_host_name)
{
    Side host;
    Side client;
    const std::uint16_t port = start_on_free_port(host.transport);
    CHECK(port != 0);
    if (port == 0)
    {
        return;
    }
    std::string error;
    CHECK(client.transport.start_client("localhost", port, error));
    CHECK(pump_until(host, client, [&] { return find(client.log, Kind::Connected) != nullptr; }));
}

// .invalid never resolves (RFC 6761). The lookup runs on the network thread, so the caller returns at
// once and hears about it through poll().
TEST(enet_unknown_host_name_fails_through_poll)
{
    Side client;
    Side idle;
    std::string error;
    const auto before = Clock::now();
    CHECK(client.transport.start_client("no-such-host.invalid", 7777, error));
    CHECK(Clock::now() - before < std::chrono::milliseconds(200));
    CHECK(error.empty());
    const auto deadline = Clock::now() + std::chrono::seconds(20);
    while (!find(client.log, Kind::Disconnected) && Clock::now() < deadline)
    {
        pump_until(client, idle, [&] { return find(client.log, Kind::Disconnected) != nullptr; });
    }
    const TransportEvent* gone = find(client.log, Kind::Disconnected);
    CHECK(gone != nullptr && gone->lost && gone->reason.find("no-such-host.invalid") != std::string::npos);
    CHECK(find(client.log, Kind::Connected) == nullptr);
    client.transport.stop();
}

TEST(enet_start_host_on_used_port_fails)
{
    EnetTransport first;
    const std::uint16_t port = start_on_free_port(first);
    CHECK(port != 0);
    if (port == 0)
    {
        return;
    }
    EnetTransport second;
    std::string error;
    CHECK(!second.start_host(port, 4, error));
    CHECK(!error.empty());
    CHECK(!second.running());
    CHECK(first.running());
}

TEST(enet_start_client_bad_host_fails)
{
    EnetTransport client;
    std::string error;
    CHECK(!client.start_client("", 7777, error));
    CHECK(!error.empty());
    CHECK(!client.running());
}

TEST(enet_idle_transport_is_safe)
{
    EnetTransport t;
    t.send(1, Bytes{1}, Channel::Reliable);  // not running, gets dropped
    t.disconnect(1);
    CHECK(t.poll().empty());
    t.stop();
    t.stop();
    CHECK(!t.running());
}
