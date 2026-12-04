#include "MultiTransport.h"

#include <algorithm>

namespace gsscoop::net
{

std::optional<MultiTransport::Route> MultiTransport::route(core::PeerId outer) const
{
    const auto it = m_routes.find(outer);
    if (it == m_routes.end())
    {
        return std::nullopt;
    }
    return it->second;
}

core::PeerId MultiTransport::outer_id(const Route& route)
{
    if (const auto it = m_ids.find(route); it != m_ids.end())
    {
        return it->second;
    }
    const core::PeerId id = m_next_id++;
    m_ids.emplace(route, id);
    m_routes.emplace(id, route);
    return id;
}

const core::Transport* MultiTransport::source(core::PeerId peer) const
{
    const auto r = route(peer);
    return r ? m_inner[r->inner] : nullptr;
}

void MultiTransport::send(core::PeerId peer, core::Bytes data, core::Channel channel)
{
    if (const auto r = route(peer))
    {
        m_inner[r->inner]->send(r->peer, std::move(data), channel);
    }
}

void MultiTransport::disconnect(core::PeerId peer)
{
    if (const auto r = route(peer))
    {
        m_inner[r->inner]->disconnect(r->peer);
    }
}

std::vector<core::TransportEvent> MultiTransport::poll()
{
    std::vector<core::TransportEvent> out;
    for (std::size_t i = 0; i < m_inner.size(); ++i)
    {
        for (auto& event : m_inner[i]->poll())
        {
            const Route r{i, event.peer};
            event.peer = outer_id(r);
            if (event.kind == core::TransportEvent::Kind::Disconnected)
            {
                m_routes.erase(event.peer);
                m_ids.erase(r);
            }
            out.push_back(std::move(event));
        }
    }
    return out;
}

void MultiTransport::stop()
{
    for (auto* inner : m_inner)
    {
        inner->stop();
    }
    m_routes.clear();
    m_ids.clear();
}

std::uint64_t MultiTransport::send_failures() const
{
    std::uint64_t total = 0;
    for (const auto* inner : m_inner)
    {
        total += inner->send_failures();
    }
    return total;
}

void MultiTransport::flush()
{
    for (auto* inner : m_inner)
    {
        inner->flush();
    }
}

bool MultiTransport::running() const
{
    return std::any_of(m_inner.begin(), m_inner.end(), [](const auto* t) { return t->running(); });
}

std::optional<int> MultiTransport::round_trip_ms(core::PeerId peer) const
{
    const auto r = route(peer);
    return r ? m_inner[r->inner]->round_trip_ms(r->peer) : std::nullopt;
}

} // namespace gsscoop::net
