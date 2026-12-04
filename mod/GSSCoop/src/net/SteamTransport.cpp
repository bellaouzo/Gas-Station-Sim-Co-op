#include "SteamTransport.h"

#include "platform/steam/SteamCallbacks.h"
#include "platform/steam/SteamNetworking.h"

#include <cstring>
#include <format>
#include <utility>

namespace gsscoop::net
{
namespace
{

using core::TransportEvent;
using platform::steam::ConnectionState;
using platform::steam::HSteamNetConnection;
namespace steam = platform::steam;

bool is_closed(ConnectionState state)
{
    return state == ConnectionState::ClosedByPeer || state == ConnectionState::ProblemDetectedLocally;
}

} // namespace

StatusChange StatusChange::from(const steam::ConnectionStatusChanged& status)
{
    const char* text = status.info.end_debug;
    return StatusChange{status.conn, status.info.listen_socket, status.info.state, status.info.end_reason,
                        std::string(text, strnlen(text, sizeof(status.info.end_debug)))};
}

SteamTransport::SteamTransport(platform::SteamNetworking& net, platform::SteamCallbacks* callbacks)
    : m_net(net), m_callbacks(callbacks)
{
}

SteamTransport::~SteamTransport()
{
    stop();
}

void SteamTransport::subscribe()
{
    if (m_callbacks != nullptr && m_listen_handle == 0)
    {
        m_listen_handle = m_callbacks->listen<steam::ConnectionStatusChanged>(
            [this](const steam::ConnectionStatusChanged& status) { on_status_changed(StatusChange::from(status)); });
    }
}

bool SteamTransport::start_host(std::string& error)
{
    stop();
    subscribe();
    m_listen_socket = m_net.listen_p2p(k_virtual_port, platform::SteamCallbacks::status_hook());
    if (m_listen_socket == steam::k_invalid_listen_socket)
    {
        error = "could not open a Steam P2P listen socket";
        stop();
        return false;
    }
    m_poll_group = m_net.create_poll_group();
    if (m_poll_group == steam::k_invalid_poll_group)
    {
        error = "could not create a Steam poll group";
        stop();
        return false;
    }
    m_hosting = true;
    m_running = true;
    return true;
}

bool SteamTransport::start_client(std::uint64_t host_steam_id, std::string& error,
                                  std::chrono::milliseconds connect_timeout)
{
    stop();
    if (host_steam_id == 0)
    {
        error = "no host Steam ID to connect to";
        return false;
    }
    subscribe();
    m_server = m_net.connect_p2p(host_steam_id, k_virtual_port, platform::SteamCallbacks::status_hook());
    if (m_server == steam::k_invalid_connection)
    {
        error = "could not start a Steam P2P connection";
        stop();
        return false;
    }
    m_connecting = true;
    m_connect_deadline = std::chrono::steady_clock::now() + connect_timeout;
    m_running = true;
    return true;
}

void SteamTransport::stop()
{
    for (const auto set : {&m_peers, &m_pending})
    {
        for (const HSteamNetConnection conn : *set)
        {
            m_net.flush(conn);
            m_net.close(conn, k_goodbye, "goodbye", true);
        }
        set->clear();
    }
    if (m_server != steam::k_invalid_connection)
    {
        m_net.flush(m_server);
        m_net.close(m_server, k_goodbye, "goodbye", true);
        m_server = steam::k_invalid_connection;
    }
    if (m_listen_socket != steam::k_invalid_listen_socket)
    {
        m_net.close_listen_socket(std::exchange(m_listen_socket, steam::k_invalid_listen_socket));
    }
    if (m_poll_group != steam::k_invalid_poll_group)
    {
        m_net.destroy_poll_group(std::exchange(m_poll_group, steam::k_invalid_poll_group));
    }
    if (m_callbacks != nullptr && m_listen_handle != 0)
    {
        m_callbacks->unlisten(std::exchange(m_listen_handle, 0));
    }
    m_connecting = false;
    m_hosting = false;
    m_running = false;
    m_unflushed.clear();
    m_failed.clear();
    m_events.clear();
}

bool SteamTransport::is_peer(core::PeerId peer) const
{
    if (m_hosting)
    {
        return m_peers.contains(peer);
    }
    return peer != steam::k_invalid_connection && peer == m_server;
}

void SteamTransport::send(core::PeerId peer, core::Bytes data, core::Channel channel)
{
    if (!m_running || !is_peer(peer))
    {
        return;
    }
    const bool reliable = channel == core::Channel::Reliable;
    const int flags = reliable ? steam::k_send_reliable : steam::k_send_unreliable;
    if (m_net.send(peer, data.data(), static_cast<std::uint32_t>(data.size()), flags))
    {
        m_unflushed.insert(peer);
        return;
    }
    ++m_send_failures;
    if (reliable && m_failed.insert(peer).second && m_warn)
    {
        m_warn(std::format("a reliable send of {} bytes to Steam connection {} failed; dropping the connection",
                           data.size(), peer));
    }
}

void SteamTransport::disconnect(core::PeerId peer)
{
    close_peer(peer, k_goodbye, "goodbye", false);
}

void SteamTransport::close_peer(core::PeerId peer, int reason, const char* debug, bool lost)
{
    if (!m_running)
    {
        return;
    }
    bool was_connected = false;
    if (m_hosting)
    {
        was_connected = m_peers.erase(peer) > 0;
        if (!was_connected && m_pending.erase(peer) == 0)
        {
            return;
        }
    }
    else
    {
        if (peer == steam::k_invalid_connection || peer != m_server)
        {
            return;
        }
        m_server = steam::k_invalid_connection;
        m_connecting = false;
        was_connected = true;
    }
    m_unflushed.erase(peer);
    m_net.flush(peer); // queued packets (e.g. a Reject) go out before the close
    m_net.close(peer, reason, debug, true);
    if (was_connected)
    {
        push(TransportEvent::Kind::Disconnected, peer, {}, lost); // Steam sends no status for a close we make
    }
}

void SteamTransport::flush_sends()
{
    for (const HSteamNetConnection conn : std::exchange(m_unflushed, {}))
    {
        if (is_peer(conn))
        {
            m_net.flush(conn);
        }
    }
}

void SteamTransport::drop_failed()
{
    for (const HSteamNetConnection conn : std::exchange(m_failed, {}))
    {
        if (is_peer(conn))
        {
            m_last_close = "a reliable send failed";
            close_peer(conn, k_send_failed, "send failed", true);
        }
    }
}

std::optional<int> SteamTransport::round_trip_ms(core::PeerId peer) const
{
    if (!m_running || !is_peer(peer))
    {
        return std::nullopt;
    }
    return m_net.ping_ms(peer);
}

std::vector<core::TransportEvent> SteamTransport::poll()
{
    if (m_running)
    {
        flush_sends();
        m_net.run_callbacks();
        if (m_callbacks != nullptr)
        {
            m_callbacks->drain();
        }
        check_connect_deadline();
        pull_messages();
        // after the callbacks, so a peer that closed on its own is reported as Steam saw it
        drop_failed();
    }
    return std::exchange(m_events, {});
}

void SteamTransport::on_status_changed(const StatusChange& change)
{
    if (!m_running)
    {
        return;
    }
    if (m_hosting)
    {
        on_host_status(change);
    }
    else
    {
        on_client_status(change);
    }
}

void SteamTransport::on_host_status(const StatusChange& change)
{
    const bool known = m_pending.contains(change.conn) || m_peers.contains(change.conn);
    if (change.state == ConnectionState::Connecting)
    {
        if (!known && change.listen_socket == m_listen_socket)
        {
            accept_incoming(change.conn);
        }
    }
    else if (change.state == ConnectionState::Connected)
    {
        if (m_pending.contains(change.conn))
        {
            promote(change.conn);
        }
    }
    else if (is_closed(change.state) && known)
    {
        closed_remotely(change);
    }
}

void SteamTransport::on_client_status(const StatusChange& change)
{
    if (change.conn == steam::k_invalid_connection || change.conn != m_server)
    {
        return;
    }
    if (change.state == ConnectionState::Connected && m_connecting)
    {
        promote(change.conn);
    }
    else if (is_closed(change.state))
    {
        closed_remotely(change);
    }
}

void SteamTransport::accept_incoming(HSteamNetConnection conn)
{
    if (!m_net.accept(conn))
    {
        m_net.close(conn, 0, "accept failed", false); // usually already dead on arrival
        return;
    }
    m_net.set_poll_group(conn, m_poll_group);
    m_pending.insert(conn);
}

void SteamTransport::promote(HSteamNetConnection conn)
{
    if (m_hosting)
    {
        m_pending.erase(conn);
        m_peers.insert(conn);
    }
    else
    {
        m_connecting = false;
    }
    push(TransportEvent::Kind::Connected, conn);
}

void SteamTransport::closed_remotely(const StatusChange& change)
{
    pull_messages(); // whatever arrived before the close (e.g. a Reject) still reaches the game first
    bool was_connected = false;
    if (m_hosting)
    {
        was_connected = m_peers.erase(change.conn) > 0;
        m_pending.erase(change.conn);
    }
    else
    {
        was_connected = true; // a failed connect is reported too, like ENet does
        m_server = steam::k_invalid_connection;
        m_connecting = false;
    }
    m_last_close = std::format("{} (reason {})", change.debug, change.end_reason);
    m_net.close(change.conn, 0, nullptr, false);
    if (was_connected)
    {
        const bool goodbye = change.state == ConnectionState::ClosedByPeer && change.end_reason == k_goodbye;
        push(TransportEvent::Kind::Disconnected, change.conn, {}, !goodbye);
    }
}

void SteamTransport::check_connect_deadline()
{
    if (!m_connecting || std::chrono::steady_clock::now() < m_connect_deadline)
    {
        return;
    }
    const HSteamNetConnection conn = std::exchange(m_server, steam::k_invalid_connection);
    m_connecting = false;
    m_last_close = "the host did not answer in time";
    m_net.close(conn, 0, "connect timeout", false);
    push(TransportEvent::Kind::Disconnected, conn, {}, true);
}

void SteamTransport::pull_messages()
{
    std::vector<platform::NetMessage> messages;
    if (m_hosting && m_poll_group != steam::k_invalid_poll_group)
    {
        m_net.receive_on_poll_group(m_poll_group, messages);
    }
    else if (!m_hosting && m_server != steam::k_invalid_connection)
    {
        m_net.receive_on_connection(m_server, messages);
    }
    for (auto& message : messages)
    {
        deliver(message);
    }
}

void SteamTransport::deliver(platform::NetMessage& message)
{
    // Status changes are queued and can trail the first messages on a new connection.
    if (m_hosting && m_pending.contains(message.conn))
    {
        promote(message.conn);
    }
    else if (!m_hosting && m_connecting && message.conn == m_server)
    {
        promote(message.conn);
    }
    if (is_peer(message.conn))
    {
        push(TransportEvent::Kind::Received, message.conn, std::move(message.data));
    }
}

void SteamTransport::push(TransportEvent::Kind kind, core::PeerId peer, core::Bytes data, bool lost)
{
    m_events.push_back(TransportEvent{kind, peer, std::move(data), lost});
}

} // namespace gsscoop::net
