#pragma once
// Fuel in the tanks of player vehicles such as Rudy (docs/systems/vehicles.md, "Implemented: Rudy's fuel").
// The host owns every level; each machine polls its own copy, clients report what their game changed and
// copy the host's level. Per vehicle it works like the station tank (FuelTankSync).
#include "core/protocol/VehicleMessages.h"
#include "core/sync/FuelTankSync.h"
#include "core/Types.h"

#include <map>
#include <optional>
#include <vector>

namespace gsscoop::core
{

class VehicleFuelSync
{
  public:
    // A change the game made since the last known level; the first reading is the baseline.
    std::optional<float> observe(NetId vehicle, float level);
    // client: observe() for a tank that follows the host. Driving drains it a little all the time, so a small
    // drain is held back and goes out as one change after k_report_every; a pour, a drain of k_report_now or an
    // empty tank goes out at once.
    static constexpr float k_report_now = 0.25f;
    static constexpr double k_report_every = 1.0;
    std::optional<float> report(NetId vehicle, float level, double now);
    // After the mod changed the tank itself, so that change isn't reported as a local one.
    void set_known(NetId vehicle, float level);
    std::optional<float> known(NetId vehicle) const;
    // client: the level this tank should hold now, the host's plus what the game changed here since the last
    // report (sent with the next observe()).
    float follow(NetId vehicle, float host_level, float local_level);
    // A different actor for the vehicle: its first reading is a new baseline.
    void rebase(NetId vehicle);

    // client: the host's level for a vehicle that can't be read yet; the latest one is kept
    void hold(const VehicleFuelMsg& msg) { m_held[msg.vehicle] = msg; }
    std::optional<VehicleFuelMsg> take_held(NetId vehicle);
    std::vector<NetId> held() const;
    // client: the host's last level, put back on a new actor
    void remember(const VehicleFuelMsg& msg) { m_last_host[msg.vehicle] = msg; }
    std::optional<VehicleFuelMsg> last_host(NetId vehicle) const;

    // host: the message to send when the level or capacity differs from what clients last got
    std::optional<VehicleFuelMsg> to_send(NetId vehicle, float level, float capacity);
    // host: send it again on the next poll (a delta came while the tank couldn't be read)
    void resend(NetId vehicle) { m_sent.erase(vehicle); }

    void reset();

  private:
    std::map<NetId, FuelTankSync> m_tanks;
    std::map<NetId, VehicleFuelMsg> m_held;
    std::map<NetId, VehicleFuelMsg> m_last_host;
    std::map<NetId, VehicleFuelMsg> m_sent;
    std::map<NetId, double> m_drain_since; // client: when the drain not reported yet began
};

// host: what to add to a tank holding level for a client's delta, kept between empty and the capacity.
float vehicle_fuel_adjust(float level, float delta, float capacity);

} // namespace gsscoop::core
