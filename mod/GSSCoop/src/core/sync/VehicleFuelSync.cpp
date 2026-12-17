#include "VehicleFuelSync.h"

#include <cmath>
#include <utility>

namespace gsscoop::core
{
namespace
{

constexpr float k_epsilon = FuelTankSync::k_epsilon;

bool differs(float a, float b)
{
    return std::fabs(a - b) >= k_epsilon;
}

} // namespace

std::optional<float> VehicleFuelSync::observe(NetId vehicle, float level)
{
    return m_tanks[vehicle].observe(level);
}

std::optional<float> VehicleFuelSync::report(NetId vehicle, float level, double now)
{
    FuelTankSync& tank = m_tanks[vehicle];
    const float unsent = tank.known() ? level - *tank.known() : 0.f;
    if (differs(unsent, 0.f))
    {
        const double since = m_drain_since.try_emplace(vehicle, now).first->second;
        if (unsent < 0.f && unsent > -k_report_now && level >= k_epsilon && now - since < k_report_every)
        {
            return std::nullopt;
        }
    }
    m_drain_since.erase(vehicle);
    return tank.observe(level);
}

void VehicleFuelSync::set_known(NetId vehicle, float level)
{
    m_tanks[vehicle].set_known(level);
}

std::optional<float> VehicleFuelSync::known(NetId vehicle) const
{
    const auto it = m_tanks.find(vehicle);
    return it == m_tanks.end() ? std::nullopt : it->second.known();
}

float VehicleFuelSync::follow(NetId vehicle, float host_level, float local_level)
{
    return m_tanks[vehicle].follow(host_level, local_level);
}

void VehicleFuelSync::rebase(NetId vehicle)
{
    m_tanks[vehicle].rebase();
    m_drain_since.erase(vehicle);
}

std::optional<VehicleFuelMsg> VehicleFuelSync::take_held(NetId vehicle)
{
    const auto it = m_held.find(vehicle);
    if (it == m_held.end())
    {
        return std::nullopt;
    }
    VehicleFuelMsg msg = it->second;
    m_held.erase(it);
    return msg;
}

std::vector<NetId> VehicleFuelSync::held() const
{
    std::vector<NetId> out;
    out.reserve(m_held.size());
    for (const auto& [id, msg] : m_held)
    {
        out.push_back(id);
    }
    return out;
}

std::optional<VehicleFuelMsg> VehicleFuelSync::last_host(NetId vehicle) const
{
    const auto it = m_last_host.find(vehicle);
    return it == m_last_host.end() ? std::nullopt : std::optional<VehicleFuelMsg>(it->second);
}

std::optional<VehicleFuelMsg> VehicleFuelSync::to_send(NetId vehicle, float level, float capacity)
{
    const VehicleFuelMsg now{vehicle, std::fmax(level, 0.f), std::fmax(capacity, 0.f)};
    const auto it = m_sent.find(vehicle);
    if (it != m_sent.end() && !differs(it->second.level, now.level) && !differs(it->second.capacity, now.capacity))
    {
        return std::nullopt;
    }
    m_sent[vehicle] = now;
    return now;
}

void VehicleFuelSync::reset()
{
    m_tanks.clear();
    m_held.clear();
    m_last_host.clear();
    m_sent.clear();
    m_drain_since.clear();
}

float vehicle_fuel_adjust(float level, float delta, float capacity)
{
    return tank_target(level, delta, capacity) - level;
}

} // namespace gsscoop::core
