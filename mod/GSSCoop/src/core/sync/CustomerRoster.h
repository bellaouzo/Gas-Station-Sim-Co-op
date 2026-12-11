#pragma once
// The host's live customers and their cars, by net id (docs/systems/customers.md). On the host it
// decides what to announce; on a client it mirrors the host's messages.
#include "core/protocol/CustomerMessages.h"
#include "EntityTable.h"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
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
    // Host: a customer announced without a car that has one now (its Vehicle wasn't set yet at
    // StartAI). `car` carries the car's class, pose, paint and setup. Returns the customer's message
    // again with the car, or nullopt if it wasn't announced on foot or already got one this way.
    std::optional<CustomerSpawnMsg> add_vehicle(EntityHandle pawn, EntityHandle vehicle, const CustomerSpawnMsg& car,
                                                const std::function<NetId()>& allocate);
    // Host: announced on foot and still without a car.
    bool on_foot(EntityHandle pawn) const { return m_on_foot.contains(id_of(pawn)); }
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
    std::set<NetId> m_on_foot;                           // host only
};

} // namespace gsscoop::core
