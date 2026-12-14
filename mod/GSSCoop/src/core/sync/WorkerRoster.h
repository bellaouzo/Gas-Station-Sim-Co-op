#pragma once
// The host's worker pawns by net id (docs/systems/workers.md). On the host it decides what to announce;
// on a client it mirrors the host's messages.
#include "core/protocol/WorkerMessages.h"
#include "EntityTable.h"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

namespace gsscoop::core
{

class WorkerRoster
{
  public:
    // Host. The id comes from `allocate` so it shares the entity id space. Returns the message to
    // broadcast, or nullopt for a pawn already known. Pawns added after settle() are fresh.
    std::optional<WorkerSpawnMsg> add(EntityHandle pawn, WorkerSpawnMsg spawn, const std::function<NetId()>& allocate);
    // Host: the workers there at the session's start are all known.
    void settle() { m_settled = true; }
    // Host: a pawn that no longer exists. Returns its id, or k_no_entity if it wasn't tracked.
    NetId remove(EntityHandle handle);
    NetId id_of(EntityHandle handle) const;
    std::vector<EntityHandle> handles() const;
    // Host: the roster for a joining player (nothing in it is fresh).
    std::vector<WorkerSpawnMsg> snapshot() const;

    // Client. False for a worker already known.
    bool on_spawn(const WorkerSpawnMsg& spawn);
    bool on_gone(NetId id);

    const WorkerSpawnMsg* find(NetId id) const;
    const std::map<NetId, WorkerSpawnMsg>& all() const { return m_workers; }
    std::size_t size() const { return m_workers.size(); }
    void clear();

  private:
    std::map<NetId, WorkerSpawnMsg> m_workers;
    std::unordered_map<EntityHandle, NetId> m_by_handle; // host only
    bool m_settled{};
};

} // namespace gsscoop::core
