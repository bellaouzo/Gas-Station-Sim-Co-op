#include "FuelTipSync.h"

#include <format>
#include <utility>

namespace gsscoop::core
{

TipRoute route_tip(bool host, PlayerId local, PlayerId from, const FuelTipMsg& msg)
{
    TipRoute route;
    route.earner = host ? from : msg.sender;
    if (route.earner == k_no_player || route.earner == local || !msg.valid())
    {
        return TipRoute{};
    }
    route.show = true;
    route.relay = host;
    return route;
}

std::string tip_text(PlayerId earner, NetId station, float amount)
{
    return std::format("player {} got a ${:.2f} tip at pump {}", earner, amount, station);
}

bool TipQueue::local(NetId station, float amount)
{
    const FuelTipMsg msg{k_no_player, station, amount};
    if (m_replaying || !msg.valid() || m_outgoing.size() >= k_max_queued)
    {
        return false;
    }
    m_outgoing.push_back(msg);
    return true;
}

std::vector<FuelTipMsg> TipQueue::take_outgoing(PlayerId local)
{
    if (local == k_no_player)
    {
        return {};
    }
    for (FuelTipMsg& msg : m_outgoing)
    {
        msg.sender = local;
    }
    return std::exchange(m_outgoing, {});
}

bool TipQueue::incoming(const FuelTipMsg& msg)
{
    if (msg.sender == k_no_player || !msg.valid() || m_incoming.size() >= k_max_queued)
    {
        return false;
    }
    m_incoming.push_back(msg);
    return true;
}

std::vector<FuelTipMsg> TipQueue::take_incoming()
{
    return std::exchange(m_incoming, {});
}

void TipQueue::clear()
{
    m_outgoing.clear();
    m_incoming.clear();
}

} // namespace gsscoop::core
