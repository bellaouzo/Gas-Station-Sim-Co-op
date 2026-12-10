#pragma once
// Parked, lamps, alarm and hood of the host's cars (docs/systems/vehicles.md). The host tracks what
// clients were told; clients keep the host's flags until the car's replica exists and note what each
// replica was given, so a respawned replica gets everything again.
#include "core/protocol/CustomerMessages.h"
#include "core/sync/EntityTable.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace gsscoop::core
{

// EVehicleHoodState: CLOSED 0, CLOSING 1, OPEN 2, OPENING 3. A hood on its way open counts as open.
inline constexpr std::uint8_t k_hood_closed = 0;
inline constexpr std::uint8_t k_hood_closing = 1;
inline constexpr std::uint8_t k_hood_open = 2;
inline constexpr std::uint8_t k_hood_opening = 3;

bool hood_is_open(std::uint8_t hood_state);
std::uint8_t vehicle_flags(bool parked, bool lamps, bool alarm, std::uint8_t hood_state);

class VehicleStateHost
{
  public:
    // The message to broadcast when the car differs from what clients last got.
    std::optional<VehicleStateMsg> observe(NetId vehicle, std::uint8_t flags);
    void forget(NetId vehicle);
    // Forgets every car missing from `live`.
    void keep_only(const std::set<NetId>& live);
    std::vector<VehicleStateMsg> snapshot() const;
    std::size_t size() const { return m_sent.size(); }
    void clear() { m_sent.clear(); }

  private:
    std::map<NetId, std::uint8_t> m_sent;
};

// What a replica needs done: `changed` holds the bits that differ from what it was last given, all of
// them for a replica that was never given anything (`fresh`).
struct VehicleChange
{
    std::uint8_t flags{};
    std::uint8_t changed{};
    bool fresh{};
};

class VehicleStateClient
{
  public:
    void on_msg(const VehicleStateMsg& msg);
    // For the replica `actor` now showing the car; nothing when it already shows the host's flags.
    // Counts the change as applied.
    std::optional<VehicleChange> take(NetId vehicle, EntityHandle actor);
    std::optional<std::uint8_t> wanted(NetId vehicle) const;
    std::vector<NetId> vehicles() const;
    void forget(NetId vehicle);
    std::size_t size() const { return m_cars.size(); }
    void clear() { m_cars.clear(); }

  private:
    struct Car
    {
        std::uint8_t wanted{};
        std::uint8_t applied{};
        EntityHandle actor{}; // the replica that was given `applied`; 0 for none yet
    };

    std::map<NetId, Car> m_cars;
};

} // namespace gsscoop::core
