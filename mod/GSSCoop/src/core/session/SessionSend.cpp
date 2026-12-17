#include "core/protocol/Protocol.h"
#include "Session.h"

#include <utility>

namespace gsscoop::core
{

void Session::say_goodbye(LeaveReason reason)
{
    const Bytes bytes = encode_checked(GoodbyeMsg{reason});
    if (m_config.role == Role::Host)
    {
        for (const auto& r : m_remotes)
        {
            transmit(r.peer, bytes, Channel::Reliable);
        }
    }
    else if (m_connected && !m_ended)
    {
        transmit(m_host_peer, bytes, Channel::Reliable);
    }
}

void Session::send_to_host(MessageRef msg)
{
    if (m_config.role == Role::Client && active())
    {
        transmit(m_host_peer, encode_checked(msg), Channel::Reliable);
    }
}

void Session::send_to_host_unreliable(MessageRef msg)
{
    if (m_config.role == Role::Client && active())
    {
        transmit(m_host_peer, encode_checked(msg), Channel::Unreliable);
    }
}

void Session::broadcast(MessageRef msg)
{
    if (m_config.role == Role::Host)
    {
        send_to_clients(msg, Channel::Reliable, PeerId{});
    }
}

void Session::broadcast_unreliable(MessageRef msg)
{
    if (m_config.role == Role::Host)
    {
        send_to_clients(msg, Channel::Unreliable, PeerId{});
    }
}

void Session::broadcast_except(PlayerId except, MessageRef msg, Channel channel)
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

void Session::send_to_player(PlayerId id, MessageRef msg)
{
    if (m_config.role != Role::Host || id == k_no_player)
    {
        return;
    }
    for (const auto& r : m_remotes)
    {
        if (r.id == id)
        {
            transmit(r.peer, encode_checked(msg), Channel::Reliable);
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
        transmit(m_host_peer, encode_checked(msg), Channel::Unreliable);
    }
}

void Session::reject(PeerId peer, RejectReason reason, std::string message)
{
    transmit(peer, encode_checked(RejectMsg{reason, std::move(message)}), Channel::Reliable);
    m_transport.disconnect(peer);
}

void Session::send_to_clients(MessageRef msg, Channel channel, PeerId except)
{
    if (!has_clients())
    {
        return;
    }
    const Bytes bytes = encode_checked(msg);
    for (const auto& r : m_remotes)
    {
        if (r.id != k_no_player && r.peer != except)
        {
            transmit(r.peer, bytes, channel);
        }
    }
}

Bytes Session::encode_checked(MessageRef msg)
{
    bool truncated = false;
    Bytes bytes = encode(msg, truncated);
    if (truncated && m_truncated_types.insert(msg.type()).second)
    {
        m_events.emplace_back(ev::Truncated{msg.type()});
    }
    return bytes;
}

void Session::transmit(PeerId peer, Bytes bytes, Channel channel)
{
    m_stats.sent(bytes);
    m_transport.send(peer, std::move(bytes), channel);
}

} // namespace gsscoop::core
