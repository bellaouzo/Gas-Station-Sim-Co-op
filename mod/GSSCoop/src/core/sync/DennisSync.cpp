#include "DennisSync.h"

namespace gsscoop::core
{

std::optional<DennisSpawnMsg> DennisRoster::add(EntityHandle pawn, DennisSpawnMsg spawn,
                                                const std::function<NetId()>& allocate)
{
    if (pawn == 0 || m_by_handle.contains(pawn))
    {
        return std::nullopt;
    }
    spawn.id = allocate();
    m_by_handle[pawn] = spawn.id;
    m_pawns[spawn.id] = spawn;
    return spawn;
}

NetId DennisRoster::remove(EntityHandle handle)
{
    const auto it = m_by_handle.find(handle);
    if (it == m_by_handle.end())
    {
        return k_no_entity;
    }
    const NetId id = it->second;
    m_by_handle.erase(it);
    m_pawns.erase(id);
    return id;
}

NetId DennisRoster::id_of(EntityHandle handle) const
{
    const auto it = m_by_handle.find(handle);
    return it != m_by_handle.end() ? it->second : k_no_entity;
}

std::vector<EntityHandle> DennisRoster::handles() const
{
    std::vector<EntityHandle> out;
    out.reserve(m_by_handle.size());
    for (const auto& [handle, id] : m_by_handle)
    {
        out.push_back(handle);
    }
    return out;
}

bool DennisRoster::on_spawn(const DennisSpawnMsg& spawn)
{
    return spawn.id != k_no_entity && m_pawns.emplace(spawn.id, spawn).second;
}

bool DennisRoster::on_gone(NetId id)
{
    return m_pawns.erase(id) > 0;
}

const DennisSpawnMsg* DennisRoster::find(NetId id) const
{
    const auto it = m_pawns.find(id);
    return it != m_pawns.end() ? &it->second : nullptr;
}

void DennisRoster::clear()
{
    m_pawns.clear();
    m_by_handle.clear();
}

std::uint8_t DennisGait::update(float speed, double now)
{
    if (speed >= k_dennis_walk_speed)
    {
        m_last_fast = now;
    }
    return m_last_fast >= 0.0 && now - m_last_fast <= k_dennis_stop_delay ? k_path_moving : k_path_idle;
}

} // namespace gsscoop::core
