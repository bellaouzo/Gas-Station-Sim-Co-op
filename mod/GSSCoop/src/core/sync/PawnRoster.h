#pragma once
// The pawns an event sends (Dennis, Elvis) by id. The host announces each pawn its scan finds once; a
// client tracks what the host announced. Spawn is the announce message, with an id field.
#include "core/Types.h"
#include "EntityTable.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gsscoop::core
{

inline constexpr std::size_t k_pawn_gone_kept = 64;

template <class Spawn> class PawnRoster
{
  public:
    // Host. Returns the message to broadcast, or nullopt for a pawn already known or one that left.
    std::optional<Spawn> add(EntityHandle pawn, Spawn spawn, const std::function<NetId()>& allocate)
    {
        if (pawn == 0 || m_by_handle.contains(pawn) || m_left.contains(pawn))
        {
            return std::nullopt;
        }
        spawn.id = allocate();
        m_by_handle[pawn] = spawn.id;
        m_pawns[spawn.id] = spawn;
        return spawn;
    }

    // Host: returns the pawn's id, or k_no_entity if it wasn't tracked. The pawn stays gone while a scan
    // still finds it, as a destroyed actor does until garbage collection.
    NetId remove(EntityHandle handle)
    {
        const auto it = m_by_handle.find(handle);
        if (it == m_by_handle.end())
        {
            return k_no_entity;
        }
        const NetId id = it->second;
        m_by_handle.erase(it);
        m_pawns.erase(id);
        m_left.insert(handle);
        return id;
    }

    // Host: the pawns a scan found. A gone pawn it no longer finds is forgotten, so a new one at the same
    // address is announced.
    void seen(const std::vector<EntityHandle>& found)
    {
        std::erase_if(m_left, [&found](EntityHandle handle) {
            return std::find(found.begin(), found.end(), handle) == found.end();
        });
    }

    NetId id_of(EntityHandle handle) const
    {
        const auto it = m_by_handle.find(handle);
        return it != m_by_handle.end() ? it->second : k_no_entity;
    }

    std::vector<EntityHandle> handles() const
    {
        std::vector<EntityHandle> out;
        out.reserve(m_by_handle.size());
        for (const auto& [handle, id] : m_by_handle)
        {
            out.push_back(handle);
        }
        return out;
    }

    // Client. False for one already known, one that left, or one never announced.
    bool on_spawn(const Spawn& spawn)
    {
        return spawn.id != k_no_entity && !m_gone.contains(spawn.id) && m_pawns.emplace(spawn.id, spawn).second;
    }

    bool on_gone(NetId id)
    {
        if (m_pawns.erase(id) == 0)
        {
            return false;
        }
        m_gone.insert(id);
        if (m_gone.size() > k_pawn_gone_kept)
        {
            m_gone.erase(m_gone.begin());
        }
        return true;
    }

    const Spawn* find(NetId id) const
    {
        const auto it = m_pawns.find(id);
        return it != m_pawns.end() ? &it->second : nullptr;
    }
    const std::map<NetId, Spawn>& all() const { return m_pawns; }
    std::size_t size() const { return m_pawns.size(); }

    void clear()
    {
        m_pawns.clear();
        m_by_handle.clear();
        m_left.clear();
        m_gone.clear();
    }

  private:
    std::map<NetId, Spawn> m_pawns;
    std::unordered_map<EntityHandle, NetId> m_by_handle; // host only
    std::unordered_set<EntityHandle> m_left;             // host only
    std::set<NetId> m_gone;                              // client only
};

} // namespace gsscoop::core
