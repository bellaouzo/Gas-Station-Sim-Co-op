#include "Session.h"

#include "StateEvents.h"
#include "core/Version.h"

#include <algorithm>
#include <format>

namespace gsscoop::core
{

Session::Session(Transport& transport, SessionConfig config) : m_transport(transport), m_config(std::move(config))
{
    m_config.identity.dlcs = normalize_dlcs(std::move(m_config.identity.dlcs));
    if (m_config.role == Role::Host)
    {
        m_local_id = k_host_player;
    }
}

std::vector<SessionEvent> Session::take_events()
{
    return std::exchange(m_events, {});
}

void Session::handle(const TransportEvent& event)
{
    using Kind = TransportEvent::Kind;
    const bool host = m_config.role == Role::Host;

    if (event.kind == Kind::Connected)
    {
        if (host)
        {
            m_remotes.push_back(Remote{event.peer, k_no_player, {}});
            return;
        }
        m_connected = true;
        m_host_peer = event.peer;
        const auto purpose = m_config.fetch_world ? HelloPurpose::World : HelloPurpose::Play;
        m_transport.send(event.peer,
                         encode_checked(HelloMsg{k_protocol_version, m_config.player_name, m_map, m_config.identity,
                                                 purpose, m_config.room}),
                         Channel::Reliable);
        return;
    }

    if (event.kind == Kind::Disconnected)
    {
        if (host)
        {
            host_disconnected(event.peer, event.lost);
        }
        else
        {
            client_disconnected(event.lost, event.reason);
        }
        return;
    }

    const auto msg = decode(event.data);
    if (!msg)
    {
        return;  // drop malformed or unknown packets
    }
    if (host)
    {
        host_receive(event.peer, *msg);
    }
    else
    {
        client_receive(*msg);
    }
}

void Session::tick(double now)
{
    if (m_config.role != Role::Host)
    {
        return;
    }
    // A connection that never says Hello, or a save transfer that stops, would hold a slot forever.
    std::vector<PeerId> stale;
    for (auto& r : m_remotes)
    {
        if (r.id != k_no_player)
        {
            continue;
        }
        const std::uint32_t acked = r.sender ? r.sender->acked() : 0;
        if (!r.waiting_since || acked != r.last_acked)
        {
            r.waiting_since = now;
            r.last_acked = acked;
        }
        const double limit = r.fetching ? k_world_stall_timeout : k_hello_timeout;
        if (now - *r.waiting_since > limit)
        {
            stale.push_back(r.peer);
        }
    }
    for (const PeerId peer : stale)
    {
        std::erase_if(m_remotes, [&](const Remote& r) { return r.peer == peer; });
        m_transport.disconnect(peer);
    }
}

void Session::host_receive(PeerId peer, const Message& msg)
{
    if (const auto* hello = std::get_if<HelloMsg>(&msg))
    {
        host_hello(peer, *hello);
        return;
    }
    if (std::holds_alternative<GoodbyeMsg>(msg))
    {
        host_disconnected(peer, false);
        m_transport.disconnect(peer);
        return;
    }
    Remote* from = find_by_peer(peer);
    if (from && from->fetching)
    {
        if (const auto* ack = std::get_if<WorldAckMsg>(&msg))
        {
            host_world_ack(*from, *ack);
        }
        return;
    }
    if (!from || from->id == k_no_player)
    {
        return;  // nothing but Hello before the handshake
    }
    if (const auto* t = std::get_if<TransformMsg>(&msg))
    {
        TransformMsg relayed = *t;
        relayed.transform.id = from->id;  // never trust the sender's claimed id
        m_events.emplace_back(ev::RemoteTransform{relayed.transform});
        send_to_clients(relayed, Channel::Unreliable, peer);
    }
    else if (auto event = event_from_client(from->id, msg))
    {
        m_events.push_back(std::move(*event));
    }
}

void Session::host_disconnected(PeerId peer, bool lost)
{
    const auto it = std::find_if(m_remotes.begin(), m_remotes.end(), [&](const Remote& r) { return r.peer == peer; });
    if (it == m_remotes.end())
    {
        return;
    }
    const PlayerId id = it->id;
    m_remotes.erase(it);
    if (id != k_no_player)
    {
        m_events.emplace_back(ev::RemoteLeft{id, lost});
        send_to_clients(PlayerLeftMsg{id}, Channel::Reliable, peer);
    }
}

void Session::client_disconnected(bool lost, const std::string& reason)
{
    if (m_ended)
    {
        return;  // the host said goodbye before closing
    }
    if (!m_connected)
    {
        client_end(reason.empty() ? "could not reach the host" : reason, false, lost);
        return;
    }
    client_end(lost ? "lost the connection to the host (timed out)" : host_leave_text(LeaveReason::LeftWorld), true,
               lost);
}

void Session::client_end(std::string reason, bool reached_host, bool timed_out)
{
    const bool was_joined = active();
    for (const auto& r : m_remotes)
    {
        m_events.emplace_back(ev::RemoteLeft{r.id, timed_out});
    }
    m_remotes.clear();
    m_local_id = k_no_player;
    m_connected = false;
    m_ended = true;
    m_events.emplace_back(ev::Ended{std::move(reason), reached_host, was_joined});
}

void Session::say_goodbye(LeaveReason reason)
{
    const Bytes bytes = encode_checked(GoodbyeMsg{reason});
    if (m_config.role == Role::Host)
    {
        for (const auto& r : m_remotes)
        {
            m_transport.send(r.peer, bytes, Channel::Reliable);
        }
    }
    else if (m_connected && !m_ended)
    {
        m_transport.send(m_host_peer, bytes, Channel::Reliable);
    }
}

void Session::client_receive(const Message& msg)
{
    if (const auto* bye = std::get_if<GoodbyeMsg>(&msg))
    {
        if (!m_ended)
        {
            client_end(host_leave_text(bye->reason), true, false);
        }
        return;
    }
    if (m_config.fetch_world && client_world(msg))
    {
        return;
    }
    if (const auto* w = std::get_if<WelcomeMsg>(&msg))
    {
        client_welcome(*w);
    }
    else if (const auto* r = std::get_if<RejectMsg>(&msg))
    {
        m_events.emplace_back(ev::Rejected{r->reason, r->message});
    }
    else if (const auto* j = std::get_if<PlayerJoinedMsg>(&msg))
    {
        m_remotes.push_back(Remote{m_host_peer, j->player.id, j->player.name});
        m_events.emplace_back(ev::RemoteJoined{j->player});
    }
    else if (const auto* l = std::get_if<PlayerLeftMsg>(&msg))
    {
        std::erase_if(m_remotes, [&](const Remote& r) { return r.id == l->id; });
        m_events.emplace_back(ev::RemoteLeft{l->id});
    }
    else if (const auto* t = std::get_if<TransformMsg>(&msg))
    {
        // Unreliable packets can land after the PlayerLeft for their sender; a puppet made from one never goes away.
        const bool known = std::any_of(m_remotes.begin(), m_remotes.end(),
                                       [&](const Remote& r) { return r.id == t->transform.id; });
        if (active() && known && t->transform.id != m_local_id)
        {
            m_events.emplace_back(ev::RemoteTransform{t->transform});
        }
    }
    else if (active())
    {
        if (auto event = event_from_host(msg))
        {
            m_events.push_back(std::move(*event));
        }
    }
}

std::vector<PlayerView> Session::players() const
{
    std::vector<PlayerView> out;
    if (!active())
    {
        return out;
    }
    const bool host = m_config.role == Role::Host;
    out.push_back(PlayerView{m_local_id, m_config.player_name, std::nullopt, true});
    for (const auto& r : m_remotes)
    {
        if (r.id == k_no_player)
        {
            continue;
        }
        std::optional<int> ping;
        if (host || r.id == k_host_player)
        {
            ping = m_transport.round_trip_ms(host ? r.peer : m_host_peer);
        }
        out.push_back(PlayerView{r.id, r.name, ping, false});
    }
    std::sort(out.begin(), out.end(), [](const PlayerView& a, const PlayerView& b) { return a.id < b.id; });
    return out;
}

bool Session::kick(PlayerId id)
{
    if (m_config.role != Role::Host || id == k_no_player || id == m_local_id)
    {
        return false;
    }
    const auto it = std::find_if(m_remotes.begin(), m_remotes.end(), [&](const Remote& r) { return r.id == id; });
    if (it == m_remotes.end())
    {
        return false;
    }
    const PeerId peer = it->peer;
    m_remotes.erase(it);
    reject(peer, RejectReason::Kicked, reject_reason_text(RejectReason::Kicked));
    m_events.emplace_back(ev::RemoteLeft{id, false});
    send_to_clients(PlayerLeftMsg{id}, Channel::Reliable, peer);
    return true;
}

void Session::send_to_host(const Message& msg)
{
    if (m_config.role == Role::Client && active())
    {
        m_transport.send(m_host_peer, encode_checked(msg), Channel::Reliable);
    }
}

void Session::send_to_host_unreliable(const Message& msg)
{
    if (m_config.role == Role::Client && active())
    {
        m_transport.send(m_host_peer, encode_checked(msg), Channel::Unreliable);
    }
}

void Session::broadcast(const Message& msg)
{
    if (m_config.role == Role::Host)
    {
        send_to_clients(msg, Channel::Reliable, PeerId{});
    }
}

void Session::broadcast_unreliable(const Message& msg)
{
    if (m_config.role == Role::Host)
    {
        send_to_clients(msg, Channel::Unreliable, PeerId{});
    }
}

void Session::broadcast_except(PlayerId except, const Message& msg, Channel channel)
{
    if (m_config.role != Role::Host)
    {
        return;
    }
    PeerId skip{};
    for (const auto& r : m_remotes)
    {
        if (except != k_no_player && r.id == except)
        {
            skip = r.peer;
        }
    }
    send_to_clients(msg, channel, skip);
}

bool Session::has_clients() const
{
    return std::any_of(m_remotes.begin(), m_remotes.end(), [](const Remote& r) { return r.id != k_no_player; });
}

void Session::send_to_player(PlayerId id, const Message& msg)
{
    if (m_config.role != Role::Host || id == k_no_player)
    {
        return;
    }
    for (const auto& r : m_remotes)
    {
        if (r.id == id)
        {
            m_transport.send(r.peer, encode_checked(msg), Channel::Reliable);
            return;
        }
    }
}

void Session::send_local_pose(const Pose& pose, double time)
{
    if (!active())
    {
        return;
    }
    const TransformMsg msg{PlayerTransform{m_local_id, ++m_seq, time, pose}};
    if (m_config.role == Role::Host)
    {
        send_to_clients(msg, Channel::Unreliable, PeerId{});
    }
    else
    {
        m_transport.send(m_host_peer, encode_checked(msg), Channel::Unreliable);
    }
}

void Session::reject(PeerId peer, RejectReason reason, std::string message)
{
    m_transport.send(peer, encode_checked(RejectMsg{reason, std::move(message)}), Channel::Reliable);
    m_transport.disconnect(peer);
}

void Session::send_to_clients(const Message& msg, Channel channel, PeerId except)
{
    const Bytes bytes = encode_checked(msg);
    for (const auto& r : m_remotes)
    {
        if (r.id != k_no_player && r.peer != except)
        {
            m_transport.send(r.peer, bytes, channel);
        }
    }
}

Bytes Session::encode_checked(const Message& msg)
{
    bool truncated = false;
    Bytes bytes = encode(msg, truncated);
    if (truncated && m_truncated_types.insert(type_of(msg)).second)
    {
        m_events.emplace_back(ev::Truncated{type_of(msg)});
    }
    return bytes;
}

PlayerId Session::next_free_id() const
{
    for (int id = k_host_player + 1; id <= k_max_players; ++id)
    {
        const bool taken =
            std::any_of(m_remotes.begin(), m_remotes.end(), [&](const Remote& r) { return r.id == id; });
        if (!taken)
        {
            return static_cast<PlayerId>(id);
        }
    }
    return k_no_player;
}

Session::Remote* Session::find_by_peer(PeerId peer)
{
    const auto it = std::find_if(m_remotes.begin(), m_remotes.end(), [&](const Remote& r) { return r.peer == peer; });
    return it == m_remotes.end() ? nullptr : &*it;
}

} // namespace gsscoop::core
