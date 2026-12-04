#include "NozzleTable.h"

namespace gsscoop::core
{

NozzleVerdict NozzleTable::receive(NetId station, PlayerId from, std::uint32_t seq, bool held, double now)
{
    if (station == k_no_entity || from == k_no_player)
    {
        return NozzleVerdict::Ignored;
    }
    auto [last, fresh] = m_last_seq.try_emplace({station, from}, seq);
    if (!fresh)
    {
        if (seq <= last->second)
        {
            return NozzleVerdict::Ignored;
        }
        last->second = seq;
    }
    if (held)
    {
        m_held[station] = Held{from, now};
        return NozzleVerdict::Moved;
    }
    auto it = m_held.find(station);
    if (it == m_held.end() || it->second.holder != from)
    {
        return NozzleVerdict::Ignored;
    }
    m_held.erase(it);
    return NozzleVerdict::Released;
}

PlayerId NozzleTable::holder(NetId station) const
{
    auto it = m_held.find(station);
    return it == m_held.end() ? k_no_player : it->second.holder;
}

std::vector<NetId> NozzleTable::expire(double now)
{
    std::vector<NetId> out;
    std::erase_if(m_held, [&](const auto& kv) {
        if (now - kv.second.heard < k_quiet_for)
        {
            return false;
        }
        out.push_back(kv.first);
        return true;
    });
    return out;
}

std::vector<NetId> NozzleTable::drop_player(PlayerId id)
{
    std::vector<NetId> out;
    std::erase_if(m_held, [&](const auto& kv) {
        if (kv.second.holder != id)
        {
            return false;
        }
        out.push_back(kv.first);
        return true;
    });
    std::erase_if(m_last_seq, [&](const auto& kv) { return kv.first.second == id; });
    return out;
}

void NozzleTable::clear()
{
    m_held.clear();
    m_last_seq.clear();
}

} // namespace gsscoop::core
