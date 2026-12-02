#include "Session.h"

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
                         encode(HelloMsg{k_protocol_version, m_config.player_name, m_map, m_config.identity, purpose}),
                         Channel::Reliable);
        return;
    }

    if (event.kind == Kind::Disconnected)
    {
        if (host)
        {
            host_disconnected(event.peer, event.lost);
            return;
        }
        const bool was_connected = m_connected;
        for (const auto& r : m_remotes)
        {
            m_events.emplace_back(ev::RemoteLeft{r.id, event.lost});
        }
        m_remotes.clear();
        m_local_id = k_no_player;
        m_connected = false;
        if (!was_connected)
        {
            m_events.emplace_back(ev::Ended{"could not reach host", false});
        }
        else
        {
            m_events.emplace_back(ev::Ended{event.lost ? "lost the connection to the host (timed out)"
                                                       : "the host closed the session"});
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

void Session::host_receive(PeerId peer, const Message& msg)
{
    if (const auto* hello = std::get_if<HelloMsg>(&msg))
    {
        host_hello(peer, *hello);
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
    else if (const auto* d = std::get_if<MoneyDeltaMsg>(&msg))
    {
        m_events.emplace_back(ev::MoneyDelta{from->id, d->delta});
    }
    else if (const auto* sd = std::get_if<ShelfDeltaMsg>(&msg))
    {
        m_events.emplace_back(ev::ShelfDelta{from->id, *sd});
    }
    else if (const auto* lc = std::get_if<LockClaimMsg>(&msg))
    {
        m_events.emplace_back(ev::LockClaim{from->id, lc->station});
    }
    else if (const auto* lr = std::get_if<LockReleaseMsg>(&msg))
    {
        m_events.emplace_back(ev::LockRelease{from->id, lr->station});
    }
    else if (const auto* wd = std::get_if<WarehouseDeltaMsg>(&msg))
    {
        m_events.emplace_back(ev::WarehouseDelta{from->id, *wd});
    }
    else if (const auto* cr = std::get_if<CheckoutResultMsg>(&msg))
    {
        m_events.emplace_back(ev::CheckoutResult{from->id, *cr});
    }
    else if (const auto* ar = std::get_if<ActionRequestMsg>(&msg))
    {
        m_events.emplace_back(ev::ActionRequest{from->id, *ar});
    }
}

void Session::host_hello(PeerId peer, const HelloMsg& hello)
{
    Remote* client = find_by_peer(peer);
    if (!client || client->id != k_no_player || client->fetching)
    {
        return;  // unknown peer or duplicate Hello
    }
    if (hello.purpose == HelloPurpose::World)
    {
        host_world_hello(peer, *client, hello);
        return;
    }
    if (host_refuses(peer, hello, true))
    {
        return;
    }
    const PlayerId id = next_free_id();
    if (id == k_no_player)
    {
        reject(peer, RejectReason::Full, "session is full");
        return;
    }

    WelcomeMsg welcome{id, {PlayerInfo{m_local_id, m_config.player_name}}, m_config.identity};
    for (const auto& r : m_remotes)
    {
        if (r.id != k_no_player)
        {
            welcome.players.push_back(PlayerInfo{r.id, r.name});
        }
    }
    client->id = id;
    client->name = hello.name;
    m_transport.send(peer, encode(welcome), Channel::Reliable);

    const PlayerInfo info{id, hello.name};
    send_to_clients(PlayerJoinedMsg{info}, Channel::Reliable, peer);
    m_events.emplace_back(ev::RemoteJoined{info});

    DlcDiff dlcs = diff_dlcs(m_config.identity.dlcs, hello.identity.dlcs);
    if (!dlcs.empty())
    {
        m_events.emplace_back(
            ev::DlcMismatch{id, hello.name, std::move(dlcs.only_host), std::move(dlcs.only_client)});
    }
}

bool Session::host_refuses(PeerId peer, const HelloMsg& hello, bool check_map)
{
    const GameIdentity& ours = m_config.identity;
    const GameIdentity& theirs = hello.identity;
    // version first: a Hello from another protocol carries nothing else we can trust
    if (hello.protocol_version != k_protocol_version)
    {
        reject(peer, RejectReason::Version,
               std::format("protocol {} != host protocol {}; install the same GSSCoop version",
                           hello.protocol_version, k_protocol_version));
        return true;
    }
    if (ours.game_build != 0 && theirs.game_build != 0 && ours.game_build != theirs.game_build)
    {
        reject(peer, RejectReason::GameBuild,
               std::format("game build {} != host game build {}; update the game on both PCs", theirs.game_build,
                           ours.game_build));
        return true;
    }
    if (theirs.mod_version != ours.mod_version)
    {
        reject(peer, RejectReason::ModVersion,
               std::format("GSSCoop {} != host GSSCoop {}; install the same version", theirs.mod_version,
                           ours.mod_version));
        return true;
    }
    if (check_map && hello.map != m_map)
    {
        reject(peer, RejectReason::MapMismatch,
               std::format("you are on '{}' but the host is on '{}'; load the same save first", hello.map, m_map));
        return true;
    }
    return false;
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

void Session::client_receive(const Message& msg)
{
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
        if (active() && t->transform.id != m_local_id)
        {
            m_events.emplace_back(ev::RemoteTransform{t->transform});
        }
    }
    else if (const auto* b = std::get_if<EntityBindMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::EntityBound{*b});
        }
    }
    else if (const auto* g = std::get_if<EntityGoneMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::EntityGone{g->id});
        }
    }
    else if (const auto* m = std::get_if<MoneyStateMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::MoneyState{m->balance});
        }
    }
    else if (const auto* ts = std::get_if<TimeSyncMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::TimeSync{*ts});
        }
    }
    else if (const auto* sc = std::get_if<ShelfContentsMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::ShelfContents{*sc});
        }
    }
    else if (const auto* ss = std::get_if<ShelfStockMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::ShelfStock{*ss});
        }
    }
    else if (const auto* ls = std::get_if<LockStateMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::LockState{*ls});
        }
    }
    else if (const auto* wc = std::get_if<WarehouseContentsMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::WarehouseContents{*wc});
        }
    }
    else if (const auto* ws = std::get_if<WarehouseStockMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::WarehouseStock{*ws});
        }
    }
    else if (const auto* res = std::get_if<ActionResultMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::ActionResult{*res});
        }
    }
    else if (const auto* app = std::get_if<ActionAppliedMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::ActionApplied{*app});
        }
    }
    else if (const auto* cs = std::get_if<CustomerSpawnMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::CustomerSpawn{*cs});
        }
    }
    else if (const auto* at = std::get_if<AiTransformsMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::AiTransforms{*at});
        }
    }
    else if (const auto* cm = std::get_if<CustomerMontageMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::CustomerMontage{*cm});
        }
    }
    else if (const auto* ca = std::get_if<CustomerAnimMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::CustomerAnim{*ca});
        }
    }
    else if (const auto* cb = std::get_if<CheckoutBasketMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::CheckoutBasket{*cb});
        }
    }
    else if (const auto* ct = std::get_if<CustomerTaskMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::CustomerTask{*ct});
        }
    }
    else if (const auto* cg = std::get_if<CustomerGoneMsg>(&msg))
    {
        if (active())
        {
            m_events.emplace_back(ev::CustomerGone{cg->id});
        }
    }
}

void Session::client_welcome(const WelcomeMsg& welcome)
{
    if (active())
    {
        return;
    }
    m_local_id = welcome.your_id;
    m_events.emplace_back(ev::Welcomed{welcome.your_id});
    std::string host_name;
    for (const auto& p : welcome.players)
    {
        m_remotes.push_back(Remote{m_host_peer, p.id, p.name});
        m_events.emplace_back(ev::RemoteJoined{p});
        if (p.id == k_host_player)
        {
            host_name = p.name;
        }
    }
    DlcDiff dlcs = diff_dlcs(welcome.host.dlcs, m_config.identity.dlcs);
    if (!dlcs.empty())
    {
        m_events.emplace_back(ev::DlcMismatch{k_host_player, std::move(host_name), std::move(dlcs.only_host),
                                              std::move(dlcs.only_client)});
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
        m_transport.send(m_host_peer, encode(msg), Channel::Reliable);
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
            m_transport.send(r.peer, encode(msg), Channel::Reliable);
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
        m_transport.send(m_host_peer, encode(msg), Channel::Unreliable);
    }
}

void Session::reject(PeerId peer, RejectReason reason, std::string message)
{
    m_transport.send(peer, encode(RejectMsg{reason, std::move(message)}), Channel::Reliable);
    m_transport.disconnect(peer);
}

void Session::send_to_clients(const Message& msg, Channel channel, PeerId except)
{
    const Bytes bytes = encode(msg);
    for (const auto& r : m_remotes)
    {
        if (r.id != k_no_player && r.peer != except)
        {
            m_transport.send(r.peer, bytes, channel);
        }
    }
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
