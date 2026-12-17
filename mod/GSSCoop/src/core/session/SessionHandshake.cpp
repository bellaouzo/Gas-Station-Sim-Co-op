// Session: the handshake. The host checks a Hello and welcomes or refuses it; the client takes the Welcome.
#include "core/protocol/SessionMessages.h"
#include "core/update/SemVer.h"
#include "core/update/VersionAdvice.h"
#include "core/Version.h"
#include "RoomCode.h"
#include "Session.h"

#include <format>

namespace gsscoop::core
{

void Session::host_hello(PeerId peer, const HelloMsg& hello)
{
    Remote* client = find_by_peer(peer);
    if (!client || client->id != k_no_player || client->fetching)
    {
        return; // unknown peer or duplicate Hello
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
    drop_stale_holder(peer, hello.rejoin_token);
    client = find_by_peer(peer);
    const auto back = m_rejoin.claim(hello.rejoin_token, m_now);
    const PlayerId id = back ? back->id : next_free_id();
    if (id == k_no_player)
    {
        reject(peer, RejectReason::Full, "session is full");
        return;
    }
    const std::uint64_t token = back ? back->token : new_token();

    WelcomeMsg welcome{id, {PlayerInfo{m_local_id, m_config.player_name}}, m_config.identity, token};
    for (const auto& r : m_remotes)
    {
        if (r.id != k_no_player)
        {
            welcome.players.push_back(PlayerInfo{r.id, r.name});
        }
    }
    client->id = id;
    client->name = hello.name;
    m_players_stale = true;
    client->token = token;
    client->key = hello.player_key;
    transmit(peer, encode_checked(welcome), Channel::Reliable);

    const PlayerInfo info{id, hello.name};
    send_to_clients(PlayerJoinedMsg{info}, Channel::Reliable, peer);
    m_events.emplace_back(ev::RemoteJoined{info, back.has_value()});

    DlcDiff dlcs = diff_dlcs(m_config.identity.dlcs, hello.identity.dlcs);
    if (!dlcs.empty())
    {
        m_events.emplace_back(ev::DlcMismatch{id, hello.name, std::move(dlcs.only_host), std::move(dlcs.only_client)});
    }
}

void Session::drop_stale_holder(PeerId peer, std::uint64_t token)
{
    if (token == 0)
    {
        return;
    }
    for (const auto& r : m_remotes)
    {
        if (r.token == token && r.peer != peer)
        {
            const PeerId stale = r.peer;
            host_disconnected(stale, true);
            m_transport.disconnect(stale);
            return;
        }
    }
}

std::uint64_t Session::new_token()
{
    std::uint64_t token = 0;
    while (token == 0)
    {
        token = m_rng();
    }
    return token;
}

bool Session::host_refuses(PeerId peer, const HelloMsg& hello, bool check_map)
{
    const GameIdentity& ours = m_config.identity;
    const GameIdentity& theirs = hello.identity;
    // version first: a Hello from another protocol carries nothing else we can trust
    if (hello.protocol_version != k_protocol_version)
    {
        reject(peer, RejectReason::Version,
               protocol_refusal(hello.protocol_version, k_protocol_version, ours.mod_version));
        m_events.emplace_back(ev::VersionRefused{hello.protocol_version > k_protocol_version});
        return true;
    }
    if (ours.game_build != 0 && theirs.game_build != 0 && ours.game_build != theirs.game_build)
    {
        reject(peer, RejectReason::GameBuild,
               std::format("game build {} != host game build {}; update the game on both PCs", theirs.game_build,
                           ours.game_build));
        m_events.emplace_back(ev::BuildRefused{hello.name, theirs.game_build, ours.game_build});
        return true;
    }
    if (theirs.mod_version != ours.mod_version)
    {
        reject(peer, RejectReason::ModVersion, mod_version_refusal(theirs.mod_version, ours.mod_version));
        std::optional<bool> newer;
        if (is_newer_version(theirs.mod_version, ours.mod_version) ||
            is_newer_version(ours.mod_version, theirs.mod_version))
        {
            newer = is_newer_version(theirs.mod_version, ours.mod_version);
        }
        m_events.emplace_back(ev::VersionRefused{newer});
        return true;
    }
    if (!room_matches(m_config.room, hello.room))
    {
        reject(peer, RejectReason::WrongRoom, "wrong room code; ask the host for it");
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

void Session::client_welcome(const WelcomeMsg& welcome)
{
    if (active())
    {
        return;
    }
    m_local_id = welcome.your_id;
    m_players_stale = true;
    m_events.emplace_back(ev::Welcomed{welcome.your_id, welcome.rejoin_token});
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

} // namespace gsscoop::core
