#include "ServeClaims.h"

#include "core/Bytes.h"

#include <utility>

namespace gsscoop::core
{

Bytes encode_serve(const ServeArgs& args)
{
    ByteWriter w;
    w.u32(args.station);
    w.u8(args.serving ? 1 : 0);
    return w.take();
}

std::optional<ServeArgs> decode_serve(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    ServeArgs args;
    args.station = r.u32();
    const std::uint8_t serving = r.u8();
    if (!r.ok() || !r.at_end() || args.station == k_no_entity || serving > 1)
    {
        return std::nullopt;
    }
    args.serving = serving == 1;
    return args;
}

bool ServeClaims::claim(PlayerId player, NetId customer, NetId station)
{
    const auto [it, added] = m_claims.try_emplace(customer, Claim{player, station});
    if (!added && it->second.player != player)
    {
        return false;
    }
    it->second.station = station;
    return true;
}

bool ServeClaims::release(PlayerId player, NetId customer)
{
    const auto it = m_claims.find(customer);
    if (it == m_claims.end() || it->second.player != player)
    {
        return false;
    }
    m_claims.erase(it);
    return true;
}

bool ServeClaims::may_finish(PlayerId player, NetId customer) const
{
    const Claim* c = find(customer);
    return !c || c->player == player;
}

std::vector<NetId> ServeClaims::release_all(PlayerId player)
{
    std::vector<NetId> freed;
    for (auto it = m_claims.begin(); it != m_claims.end();)
    {
        if (it->second.player == player)
        {
            freed.push_back(it->first);
            it = m_claims.erase(it);
        }
        else
        {
            ++it;
        }
    }
    return freed;
}

const ServeClaims::Claim* ServeClaims::find(NetId customer) const
{
    const auto it = m_claims.find(customer);
    return it == m_claims.end() ? nullptr : &it->second;
}

void ServeTracker::update(const std::map<NetId, NetId>& serving, const std::set<NetId>& paid)
{
    for (const auto& [customer, station] : serving)
    {
        if (!paid.contains(customer) && m_serving.emplace(customer, station).second)
        {
            m_changes.push_back({customer, station, true});
        }
    }
    for (auto it = m_serving.begin(); it != m_serving.end();)
    {
        if (serving.contains(it->first) && !paid.contains(it->first))
        {
            ++it;
            continue;
        }
        if (!paid.contains(it->first))
        {
            m_changes.push_back({it->first, it->second, false});
        }
        it = m_serving.erase(it);
    }
}

std::vector<ServeChange> ServeTracker::take()
{
    return std::exchange(m_changes, {});
}

void ServeTracker::clear()
{
    m_serving.clear();
    m_changes.clear();
}

} // namespace gsscoop::core
