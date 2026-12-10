#pragma once
// The host's live customers and their cars, by net id (docs/systems/customers.md). On the host it
// decides what to announce; on a client it mirrors the host's messages.
#include "core/protocol/CustomerMessages.h"
#include "EntityTable.h"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

namespace gsscoop::core
{

class CustomerRoster
{
  public:
    // Host. `spawn` carries everything but the ids, which come from `allocate` so they share the
    // entity id space. Returns the message to broadcast, or nullopt for a customer already known.
    // vehicle 0 = no car; a car already known keeps its id.
    std::optional<CustomerSpawnMsg> add(EntityHandle pawn, EntityHandle vehicle, CustomerSpawnMsg spawn,
                                        const std::function<NetId()>& allocate);
    // Host: an actor that no longer exists. Returns its id, or k_no_entity if it wasn't tracked.
    NetId remove(EntityHandle handle);
    std::vector<EntityHandle> handles() const;
    NetId id_of(EntityHandle handle) const;
    // Host: every live customer, for a joining player.
    std::vector<CustomerSpawnMsg> snapshot() const;

    // Client.
    void on_spawn(const CustomerSpawnMsg& spawn);
    void on_gone(NetId id);

    const CustomerSpawnMsg* find(NetId id) const;
    const std::map<NetId, CustomerSpawnMsg>& all() const { return m_customers; }
    std::size_t customers() const { return m_customers.size(); }
    void clear();

  private:
    void forget(NetId id);

    std::map<NetId, CustomerSpawnMsg> m_customers;
    std::unordered_map<EntityHandle, NetId> m_by_handle; // host only: customers and cars
};

} // namespace gsscoop::core
