#include "CustomerRoster.h"

#include <utility>

namespace gsscoop::core
{

std::optional<CustomerSpawnMsg> CustomerRoster::add(EntityHandle pawn, EntityHandle vehicle, CustomerSpawnMsg spawn,
                                                    const std::function<NetId()>& allocate)
{
    if (pawn == 0 || m_by_handle.contains(pawn))
    {
        return std::nullopt;
    }
    spawn.id = allocate();
    m_by_handle[pawn] = spawn.id;
    spawn.vehicle = k_no_entity;
    if (vehicle != 0)
    {
        const auto it = m_by_handle.find(vehicle);
        spawn.vehicle = it != m_by_handle.end() ? it->second : allocate();
        m_by_handle[vehicle] = spawn.vehicle;
    }
    else
    {
        spawn.vehicle_class.clear();
        spawn.paint_colors.clear();
        spawn.paint_scalars.clear();
        spawn.vehicle_setup = 0;
        m_on_foot.insert(spawn.id);
    }
    m_customers[spawn.id] = spawn;
    return spawn;
}

std::optional<CustomerSpawnMsg> CustomerRoster::add_vehicle(EntityHandle pawn, EntityHandle vehicle,
                                                            const CustomerSpawnMsg& car,
                                                            const std::function<NetId()>& allocate)
{
    const NetId id = id_of(pawn);
    const auto it = m_customers.find(id);
    if (vehicle == 0 || it == m_customers.end() || m_on_foot.erase(id) == 0)
    {
        return std::nullopt;
    }
    CustomerSpawnMsg& spawn = it->second;
    const auto known = m_by_handle.find(vehicle);
    spawn.vehicle = known != m_by_handle.end() ? known->second : allocate();
    m_by_handle[vehicle] = spawn.vehicle;
    spawn.vehicle_class = car.vehicle_class;
    spawn.vehicle_pos = car.vehicle_pos;
    spawn.vehicle_rot = car.vehicle_rot;
    spawn.paint_colors = car.paint_colors;
    spawn.paint_scalars = car.paint_scalars;
    spawn.vehicle_setup = car.vehicle_setup;
    return spawn;
}

NetId CustomerRoster::remove(EntityHandle handle)
{
    const auto it = m_by_handle.find(handle);
    if (it == m_by_handle.end())
    {
        return k_no_entity;
    }
    const NetId id = it->second;
    m_by_handle.erase(it);
    forget(id);
    return id;
}

std::vector<EntityHandle> CustomerRoster::handles() const
{
    std::vector<EntityHandle> out;
    out.reserve(m_by_handle.size());
    for (const auto& [handle, id] : m_by_handle)
    {
        out.push_back(handle);
    }
    return out;
}

NetId CustomerRoster::id_of(EntityHandle handle) const
{
    const auto it = m_by_handle.find(handle);
    return it != m_by_handle.end() ? it->second : k_no_entity;
}

std::vector<CustomerSpawnMsg> CustomerRoster::snapshot() const
{
    std::vector<CustomerSpawnMsg> out;
    out.reserve(m_customers.size());
    for (const auto& [id, spawn] : m_customers)
    {
        out.push_back(spawn);
    }
    return out;
}

void CustomerRoster::on_spawn(const CustomerSpawnMsg& spawn)
{
    m_customers[spawn.id] = spawn;
}

void CustomerRoster::on_gone(NetId id)
{
    forget(id);
}

const CustomerSpawnMsg* CustomerRoster::find(NetId id) const
{
    const auto it = m_customers.find(id);
    return it != m_customers.end() ? &it->second : nullptr;
}

void CustomerRoster::clear()
{
    m_customers.clear();
    m_by_handle.clear();
    m_on_foot.clear();
}

// The id is a customer (dropped) or a car (its customers walk on without it).
void CustomerRoster::forget(NetId id)
{
    if (m_customers.erase(id) > 0)
    {
        m_on_foot.erase(id);
        return;
    }
    for (auto& [cid, spawn] : m_customers)
    {
        if (spawn.vehicle == id)
        {
            spawn.vehicle = k_no_entity;
            spawn.vehicle_class.clear();
            spawn.paint_colors.clear();
            spawn.paint_scalars.clear();
            spawn.vehicle_setup = 0;
        }
    }
}

} // namespace gsscoop::core
