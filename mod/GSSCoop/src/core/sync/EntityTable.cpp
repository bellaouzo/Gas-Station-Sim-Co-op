#include "EntityTable.h"

#include <algorithm>
#include <cstddef>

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

void BindRun::bound(NetId id, std::size_t table_size)
{
    m_ids.push_back(id);
    if (m_ids.size() > 2 * table_size + 64)
    {
        m_ids.erase(m_ids.begin(), m_ids.end() - static_cast<std::ptrdiff_t>(table_size));
    }
}

std::optional<std::vector<NetId>> BindRun::finish(const std::vector<NetId>& have, std::uint32_t count)
{
    std::vector<NetId> run;
    if (count <= m_ids.size())
    {
        run.assign(m_ids.end() - static_cast<std::ptrdiff_t>(count), m_ids.end());
    }
    const bool whole = run.size() == count &&
                       std::adjacent_find(run.begin(), run.end(), [](NetId a, NetId b) { return a >= b; }) == run.end();
    m_ids.clear();
    if (!whole)
    {
        return std::nullopt;
    }
    std::vector<NetId> extra;
    for (const NetId id : have)
    {
        if (!std::binary_search(run.begin(), run.end(), id))
        {
            extra.push_back(id);
        }
    }
    return extra;
}

std::string kinds_and_ids(const EntityTable& table, const std::vector<NetId>& ids, std::size_t most)
{
    std::string out;
    for (std::size_t i = 0; i < ids.size() && i < most; ++i)
    {
        const EntityDesc* d = table.desc(ids[i]);
        out += std::string(i ? ", " : "") + (d && d->kind == EntityKind::Placed ? "placed " : "path ") +
               std::to_string(ids[i]);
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
