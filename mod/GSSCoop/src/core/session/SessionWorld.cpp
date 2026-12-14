// Session: sending the host's save to a client that asked for it (docs/protocol.md, "World").
#include "core/protocol/Protocol.h"
#include "Session.h"

namespace gsscoop::core
{

void Session::host_world_hello(PeerId peer, Remote& client, const HelloMsg& hello)
{
    // the client loads the host's save next, so its own map doesn't matter
    if (host_refuses(peer, hello, false))
    {
        return;
    }
    // A fetcher holds no player id, so its own fetch can't make its later join look full.
    if (next_free_id() == k_no_player)
    {
        reject(peer, RejectReason::Full, "session is full");
        return;
    }
    client.fetching = true;
    client.name = hello.name;
    m_events.emplace_back(ev::WorldRequested{peer, hello.name});
}

void Session::serve_world(PeerId peer, std::shared_ptr<const Bytes> data, std::string file)
{
    Remote* client = find_by_peer(peer);
    if (m_config.role != Role::Host || !client || !client->fetching || client->sender || !data || data->empty() ||
        data->size() > k_max_world_size)
    {
        return;
    }
    const WorldBeginMsg begin{static_cast<std::uint32_t>(data->size()), crc32(*data), std::move(file), m_map};
    transmit(peer, encode(begin), Channel::Reliable);
    client->sender.emplace(std::move(data));
    client->waiting_since.reset(); // the host's own save time doesn't count against the transfer
    for (const auto& chunk : client->sender->start())
    {
        transmit(peer, encode(chunk), Channel::Reliable);
    }
}

void Session::refuse_world(PeerId peer, std::string message)
{
    const Remote* client = find_by_peer(peer);
    if (m_config.role == Role::Host && client && client->fetching)
    {
        reject(peer, RejectReason::NoWorld, std::move(message));
    }
}

void Session::hold_world(PeerId peer, WorldWaitReason reason, std::uint16_t seconds)
{
    Remote* client = find_by_peer(peer);
    if (m_config.role != Role::Host || !client || !client->fetching || client->sender)
    {
        return;
    }
    transmit(peer, encode(WorldWaitMsg{reason, seconds, m_map}), Channel::Reliable);
    client->waiting_since.reset(); // the stall clock starts again at the next tick
}

void Session::host_world_ack(Remote& client, const WorldAckMsg& ack)
{
    if (!client.sender)
    {
        return;
    }
    for (const auto& chunk : client.sender->on_ack(ack.received))
    {
        transmit(client.peer, encode(chunk), Channel::Reliable);
    }
}

bool Session::client_world(const Message& msg)
{
    if (const auto* wait = std::get_if<WorldWaitMsg>(&msg))
    {
        if (!m_world.started())
        {
            m_events.emplace_back(ev::WorldWait{wait->reason, wait->seconds, wait->map});
        }
        return true;
    }
    if (const auto* begin = std::get_if<WorldBeginMsg>(&msg))
    {
        if (!m_world.started())
        {
            m_world.begin(*begin);
        }
        return true;
    }
    const auto* chunk = std::get_if<WorldChunkMsg>(&msg);
    if (!chunk)
    {
        return false;
    }
    const auto step = m_world.on_chunk(*chunk);
    if (step == WorldReceiver::Step::Bad)
    {
        m_events.emplace_back(ev::Ended{"the host's save arrived damaged"});
        m_transport.disconnect(m_host_peer);
        return true;
    }
    transmit(m_host_peer, encode(WorldAckMsg{m_world.received()}), Channel::Reliable);
    if (step == WorldReceiver::Step::Done)
    {
        const WorldBeginMsg info = m_world.info();
        m_events.emplace_back(ev::WorldReceived{m_world.take(), info.file, info.map});
    }
    return true;
}

} // namespace gsscoop::core
