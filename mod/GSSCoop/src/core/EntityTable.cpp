#include "EntityTable.h"

namespace gsscoop::core
{

void EntityTable::put(NetId id, EntityDesc desc)
{
    if (id == k_no_entity)
    {
        return;
    }
    m_entries[id].desc = std::move(desc);
    if (id >= m_next)
    {
        m_next = id + 1;
    }
}

bool EntityTable::bind(NetId id, EntityHandle handle)
{
    auto it = m_entries.find(id);
    if (it == m_entries.end())
    {
        return false;
    }
    if (const NetId previous = id_of(handle); previous != k_no_entity && previous != id)
    {
        m_entries[previous].handle.reset();
    }
    if (it->second.handle)
    {
        m_by_handle.erase(*it->second.handle);
    }
    it->second.handle = handle;
    m_by_handle[handle] = id;
    return true;
}

void EntityTable::unbind(NetId id)
{
    auto it = m_entries.find(id);
    if (it != m_entries.end() && it->second.handle)
    {
        m_by_handle.erase(*it->second.handle);
        it->second.handle.reset();
    }
}

void EntityTable::remove(NetId id)
{
    unbind(id);
    m_entries.erase(id);
}

void EntityTable::clear()
{
    m_entries.clear();
    m_by_handle.clear();
    m_next = 1;
}

const EntityDesc* EntityTable::desc(NetId id) const
{
    auto it = m_entries.find(id);
    return it == m_entries.end() ? nullptr : &it->second.desc;
}

std::optional<EntityHandle> EntityTable::handle(NetId id) const
{
    auto it = m_entries.find(id);
    return it == m_entries.end() ? std::nullopt : it->second.handle;
}

NetId EntityTable::id_of(EntityHandle handle) const
{
    auto it = m_by_handle.find(handle);
    return it == m_by_handle.end() ? k_no_entity : it->second;
}

std::vector<NetId> EntityTable::ids() const
{
    std::vector<NetId> out;
    out.reserve(m_entries.size());
    for (const auto& [id, entry] : m_entries)
    {
        out.push_back(id);
    }
    return out;
}

std::vector<NetId> EntityTable::unbound() const
{
    std::vector<NetId> out;
    for (const auto& [id, entry] : m_entries)
    {
        if (!entry.handle)
        {
            out.push_back(id);
        }
    }
    return out;
}

std::optional<std::size_t> match_placed(const Vec3& pos, std::span<const Vec3> candidates, float tolerance)
{
    std::optional<std::size_t> best;
    float best_d2 = tolerance * tolerance;
    for (std::size_t i = 0; i < candidates.size(); ++i)
    {
        const float dx = candidates[i].x - pos.x;
        const float dy = candidates[i].y - pos.y;
        const float dz = candidates[i].z - pos.z;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 <= best_d2)
        {
            best_d2 = d2;
            best = i;
        }
    }
    return best;
}

} // namespace gsscoop::core
