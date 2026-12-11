#include "VehicleStates.h"

#include <utility>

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

Bytes encode_hood_click(bool open)
{
    return Bytes{static_cast<std::uint8_t>(open ? 1 : 0)};
}

std::optional<bool> decode_hood_click(std::span<const std::uint8_t> args)
{
    if (args.size() != 1 || args[0] > 1)
    {
        return std::nullopt;
    }
    return args[0] == 1;
}

HoodCheck check_hood_click(bool car, bool parked, std::optional<std::uint8_t> hood_state, bool open)
{
    if (!car)
    {
        return HoodCheck::NoCar;
    }
    if (!parked)
    {
        return HoodCheck::NotParked;
    }
    if (!hood_state || *hood_state > k_hood_opening)
    {
        return HoodCheck::Unknown;
    }
    return hood_is_open(*hood_state) == open ? HoodCheck::Already : HoodCheck::Toggle;
}

const char* hood_check_text(HoodCheck check)
{
    switch (check)
    {
    case HoodCheck::Toggle:
        return "toggled";
    case HoodCheck::Already:
        return "already that way";
    case HoodCheck::NoCar:
        return "no such car";
    case HoodCheck::NotParked:
        return "the car isn't parked";
    case HoodCheck::Unknown:
        return "hood state unknown";
    }
    return "?";
}

bool HoodAsks::add(NetId vehicle, bool open)
{
    if (vehicle == k_no_entity || m_waiting.contains(vehicle))
    {
        return false;
    }
    m_waiting.insert(vehicle);
    m_new.emplace_back(vehicle, open);
    return true;
}

std::vector<std::pair<NetId, bool>> HoodAsks::take_new()
{
    return std::exchange(m_new, {});
}

void HoodAsks::answered(NetId vehicle)
{
    m_waiting.erase(vehicle);
}

void HoodAsks::clear()
{
    m_new.clear();
    m_waiting.clear();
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
