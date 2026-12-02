#include "LockTable.h"

namespace gsscoop::core
{

bool LockTable::claim(NetId station, PlayerId player)
{
    if (station == k_no_entity || player == k_no_player)
    {
        return false;
    }
    const auto [it, inserted] = m_holders.try_emplace(station, player);
    return inserted || it->second == player;
}

bool LockTable::release(NetId station, PlayerId player)
{
    const auto it = m_holders.find(station);
    if (it == m_holders.end() || it->second != player)
    {
        return false;
    }
    m_holders.erase(it);
    return true;
}

std::vector<NetId> LockTable::release_all(PlayerId player)
{
    std::vector<NetId> freed;
    for (auto it = m_holders.begin(); it != m_holders.end();)
    {
        if (it->second == player)
        {
            freed.push_back(it->first);
            it = m_holders.erase(it);
        }
        else
        {
            ++it;
        }
    }
    return freed;
}

void LockTable::set(NetId station, PlayerId holder)
{
    if (holder == k_no_player)
    {
        m_holders.erase(station);
    }
    else
    {
        m_holders[station] = holder;
    }
}

PlayerId LockTable::holder(NetId station) const
{
    const auto it = m_holders.find(station);
    return it == m_holders.end() ? k_no_player : it->second;
}

bool LockTable::blocked_for(NetId station, PlayerId player) const
{
    const PlayerId h = holder(station);
    return h != k_no_player && h != player;
}

} // namespace gsscoop::core
