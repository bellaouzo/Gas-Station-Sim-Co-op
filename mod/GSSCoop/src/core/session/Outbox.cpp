#include "Outbox.h"

#include <utility>

namespace gsscoop::core
{

void Outbox::to_host(Message msg, Channel channel)
{
    m_queue.push_back({Target::Host, k_host_player, channel, std::move(msg)});
}

void Outbox::broadcast(Message msg, Channel channel)
{
    m_queue.push_back({Target::All, k_no_player, channel, std::move(msg)});
}

void Outbox::broadcast_except(PlayerId except, Message msg, Channel channel)
{
    m_queue.push_back({Target::AllBut, except, channel, std::move(msg)});
}

void Outbox::to_player(PlayerId id, Message msg)
{
    m_queue.push_back({Target::Player, id, Channel::Reliable, std::move(msg)});
}

void Outbox::flush(Session& session)
{
    const auto queue = std::exchange(m_queue, {});
    for (const auto& e : queue)
    {
        const bool reliable = e.channel == Channel::Reliable;
        switch (e.target)
        {
        case Target::Host:
            reliable ? session.send_to_host(e.msg) : session.send_to_host_unreliable(e.msg);
            break;
        case Target::All:
            reliable ? session.broadcast(e.msg) : session.broadcast_unreliable(e.msg);
            break;
        case Target::AllBut:
            session.broadcast_except(e.player, e.msg, e.channel);
            break;
        case Target::Player:
            session.send_to_player(e.player, e.msg);
            break;
        }
    }
}

} // namespace gsscoop::core
