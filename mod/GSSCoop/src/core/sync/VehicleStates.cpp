#include "VehicleStates.h"

namespace gsscoop::core
{

bool hood_is_open(std::uint8_t hood_state)
{
    return hood_state == k_hood_open || hood_state == k_hood_opening;
}

std::uint8_t vehicle_flags(bool parked, bool lamps, bool alarm, std::uint8_t hood_state)
{
    return static_cast<std::uint8_t>((parked ? k_vehicle_parked : 0) | (lamps ? k_vehicle_lamps : 0) |
                                     (alarm ? k_vehicle_alarm : 0) |
                                     (hood_is_open(hood_state) ? k_vehicle_hood_open : 0));
}

std::optional<VehicleStateMsg> VehicleStateHost::observe(NetId vehicle, std::uint8_t flags)
{
    flags &= k_vehicle_flags;
    if (vehicle == k_no_entity)
    {
        return std::nullopt;
    }
    const auto it = m_sent.find(vehicle);
    if (it != m_sent.end() && it->second == flags)
    {
        return std::nullopt;
    }
    m_sent[vehicle] = flags;
    return VehicleStateMsg{vehicle, flags};
}

void VehicleStateHost::forget(NetId vehicle)
{
    m_sent.erase(vehicle);
}

void VehicleStateHost::keep_only(const std::set<NetId>& live)
{
    std::erase_if(m_sent, [&live](const auto& e) { return !live.contains(e.first); });
}

std::vector<VehicleStateMsg> VehicleStateHost::snapshot() const
{
    std::vector<VehicleStateMsg> out;
    for (const auto& [vehicle, flags] : m_sent)
    {
        out.push_back(VehicleStateMsg{vehicle, flags});
    }
    return out;
}

void VehicleStateClient::on_msg(const VehicleStateMsg& msg)
{
    if (msg.vehicle != k_no_entity)
    {
        m_cars[msg.vehicle].wanted = msg.flags & k_vehicle_flags;
    }
}

std::optional<VehicleChange> VehicleStateClient::take(NetId vehicle, EntityHandle actor)
{
    const auto it = m_cars.find(vehicle);
    if (it == m_cars.end() || actor == 0)
    {
        return std::nullopt;
    }
    Car& car = it->second;
    const bool fresh = car.actor != actor;
    if (!fresh && car.applied == car.wanted)
    {
        return std::nullopt;
    }
    const std::uint8_t changed = fresh ? k_vehicle_flags : static_cast<std::uint8_t>(car.applied ^ car.wanted);
    car.actor = actor;
    car.applied = car.wanted;
    return VehicleChange{car.wanted, changed, fresh};
}

std::optional<std::uint8_t> VehicleStateClient::wanted(NetId vehicle) const
{
    const auto it = m_cars.find(vehicle);
    return it == m_cars.end() ? std::nullopt : std::optional<std::uint8_t>(it->second.wanted);
}

std::vector<NetId> VehicleStateClient::vehicles() const
{
    std::vector<NetId> out;
    for (const auto& [vehicle, car] : m_cars)
    {
        out.push_back(vehicle);
    }
    return out;
}

void VehicleStateClient::forget(NetId vehicle)
{
    m_cars.erase(vehicle);
}

} // namespace gsscoop::core
