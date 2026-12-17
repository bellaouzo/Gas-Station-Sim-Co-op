#include "Outbox.h"

#include "core/protocol/Protocol.h"

#include <utility>

namespace gsscoop::core
{

struct Outbox::Entry
{
    Target target;
    PlayerId player;
    Channel channel;
    Message msg;
};

Outbox::Outbox() = default;
Outbox::~Outbox() = default;

void Outbox::to_host(MessageRef msg, Channel channel)
{
    m_queue.push_back({Target::Host, k_host_player, channel, to_message(msg)});
}

void Outbox::broadcast(MessageRef msg, Channel channel)
{
    m_queue.push_back({Target::All, k_no_player, channel, to_message(msg)});
}

void Outbox::broadcast_except(PlayerId except, MessageRef msg, Channel channel)
{
    m_queue.push_back({Target::AllBut, except, channel, to_message(msg)});
}

void Outbox::to_player(PlayerId id, MessageRef msg)
{
    m_queue.push_back({Target::Player, id, Channel::Reliable, to_message(msg)});
}

void Outbox::clear()
{
    m_queue.clear();
}

std::size_t Outbox::size() const
{
    return m_queue.size();
}

void Outbox::flush(Session& session)
{
    // Nothing queued, or a send that came back in here: what it queued goes with the next flush.
    if (m_queue.empty() || !m_sending.empty())
    {
        return;
    }
    std::swap(m_queue, m_sending);
    // Emptied on the way out, also when a send throws, or the next flush would send nothing.
    struct Emptied
    {
        std::vector<Entry>& batch;
        ~Emptied()
        {
            batch.clear();
        }
    } emptied{m_sending};
    for (const auto& e : m_sending)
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
