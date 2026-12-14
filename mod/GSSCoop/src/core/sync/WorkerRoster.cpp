#include "WorkerRoster.h"

namespace gsscoop::core
{

std::optional<WorkerSpawnMsg> WorkerRoster::add(EntityHandle pawn, WorkerSpawnMsg spawn,
                                                const std::function<NetId()>& allocate)
{
    if (pawn == 0 || m_by_handle.contains(pawn))
    {
        return std::nullopt;
    }
    spawn.id = allocate();
    spawn.fresh = m_settled;
    m_by_handle[pawn] = spawn.id;
    m_workers[spawn.id] = spawn;
    return spawn;
}

NetId WorkerRoster::remove(EntityHandle handle)
{
    const auto it = m_by_handle.find(handle);
    if (it == m_by_handle.end())
    {
        return k_no_entity;
    }
    const NetId id = it->second;
    m_by_handle.erase(it);
    m_workers.erase(id);
    return id;
}

NetId WorkerRoster::id_of(EntityHandle handle) const
{
    const auto it = m_by_handle.find(handle);
    return it != m_by_handle.end() ? it->second : k_no_entity;
}

std::vector<EntityHandle> WorkerRoster::handles() const
{
    std::vector<EntityHandle> out;
    out.reserve(m_by_handle.size());
    for (const auto& [handle, id] : m_by_handle)
    {
        out.push_back(handle);
    }
    return out;
}

std::vector<WorkerSpawnMsg> WorkerRoster::snapshot() const
{
    std::vector<WorkerSpawnMsg> out;
    out.reserve(m_workers.size());
    for (const auto& [id, spawn] : m_workers)
    {
        out.push_back(spawn);
        out.back().fresh = false;
    }
    return out;
}

bool WorkerRoster::on_spawn(const WorkerSpawnMsg& spawn)
{
    return m_workers.emplace(spawn.id, spawn).second;
}

bool WorkerRoster::on_gone(NetId id)
{
    return m_workers.erase(id) > 0;
}

const WorkerSpawnMsg* WorkerRoster::find(NetId id) const
{
    const auto it = m_workers.find(id);
    return it != m_workers.end() ? &it->second : nullptr;
}

void WorkerRoster::clear()
{
    m_workers.clear();
    m_by_handle.clear();
    m_settled = false;
}

} // namespace gsscoop::core
