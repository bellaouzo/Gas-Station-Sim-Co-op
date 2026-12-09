#include "LossyTransport.h"

#include <utility>

namespace gsscoop::net
{

LossyTransport::LossyTransport(core::Transport& inner, const core::LossPolicy& policy, std::function<double()> clock)
    : m_inner(inner), m_model(policy), m_clock(std::move(clock))
{
}

void LossyTransport::forward(std::vector<core::HeldPacket> packets)
{
    for (auto& p : packets)
    {
        m_inner.send(p.peer, std::move(p.data), p.channel);
    }
}

void LossyTransport::send(core::PeerId peer, core::Bytes data, core::Channel channel)
{
    m_model.push(peer, std::move(data), channel, m_clock());
}

void LossyTransport::disconnect(core::PeerId peer)
{
    // a Reject or Goodbye sent just before must still go out first
    forward(m_model.take_peer(peer));
    m_inner.disconnect(peer);
}

std::vector<core::TransportEvent> LossyTransport::poll()
{
    forward(m_model.take_due(m_clock()));
    auto events = m_inner.poll();
    for (const auto& e : events)
    {
        if (e.kind == core::TransportEvent::Kind::Disconnected)
        {
            m_model.take_peer(e.peer); // the id may be handed to the next connection
        }
    }
    return events;
}

void LossyTransport::stop()
{
    forward(m_model.take_all());
    m_inner.stop();
}

void LossyTransport::flush()
{
    forward(m_model.take_due(m_clock()));
    m_inner.flush();
}

} // namespace gsscoop::net
