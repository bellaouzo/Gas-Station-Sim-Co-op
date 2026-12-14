#pragma once
// The office PC's delivery status on a client (docs/systems/orders.md). The game shows a delivery while
// the vehicle class is in AIManager.ComingVehicles or its driver runs the delivery task; a client's
// replicas have no driver task, so the client puts the class into its own ComingVehicles while the
// host's vehicle is queued or on its way.
#include "core/protocol/DeliveryMessages.h"
#include "CustomerRoster.h"
#include "CustomerTasks.h"
#include "DeliverySync.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace gsscoop::core
{

struct DeliveryVehicle
{
    std::uint8_t bit;
    std::string_view vehicle_class; // short class name
    std::string_view task;          // the driver's task until the delivery is done
    std::string_view what;          // for logs
};

inline constexpr std::array<DeliveryVehicle, 4> k_delivery_vehicles{{
    {k_coming_products, "ProductsTruck_BP_C", "GoToMagazine_C", "products truck"},
    {k_coming_fuel, "OilTruck_BP_C", "GoToFuelMagazine_C", "fuel tanker"},
    {k_coming_painting, "RepaintTruck_BP_C", "GoToRepaintSpot_C", "painters' truck"},
    {k_coming_garbage, "TrashTruck_BP_C", "GoToGarbage_C", "garbage truck"},
}};

// By short class name or full path; null for any other class.
const DeliveryVehicle* delivery_vehicle(std::string_view vehicle_class);

// What the host's PC would show as on its way: what it queued, a products truck that still has its
// goods, and a tanker, painter or garbage truck whose driver still runs the delivery task (or has no
// task yet).
std::uint8_t coming_kinds(std::uint8_t queued, const DeliveryClient& trucks, const CustomerRoster& roster,
                          const CustomerTasks& tasks);

// "products truck queued, fuel tanker not queued, painters' truck not queued, garbage truck not queued"
std::string queue_text(std::uint8_t queued);

// Holds each kind a few seconds after its reason ends, so the step from queued to on the road (the
// host's queue empties a moment before the truck is reported) doesn't take the entry out and back in.
class ComingHold
{
  public:
    static constexpr double k_hold = 3.0;

    std::uint8_t update(std::uint8_t wanted, double now);
    void clear() { m_until = {}; }

  private:
    std::array<double, k_delivery_vehicles.size()> m_until{};
};

} // namespace gsscoop::core
