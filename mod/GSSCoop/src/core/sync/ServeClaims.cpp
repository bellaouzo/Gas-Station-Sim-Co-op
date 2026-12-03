#include "ServeClaims.h"

#include "core/Bytes.h"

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

} // namespace gsscoop::core
