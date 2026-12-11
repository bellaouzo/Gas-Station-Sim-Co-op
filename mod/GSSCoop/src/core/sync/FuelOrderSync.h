#pragma once
// Fuel ordered on a client (docs/systems/fuel.md, "Implemented: a client's fuel order"). The host puts it
// into its own pending fuel for its next tanker and pours what no tanker took straight into the tank.
#include "core/Types.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace gsscoop::core
{

// What a client's pending fuel grew by, or 0 for float noise or a drop.
float fuel_gained(float before, float after);

// Host: client orders waiting in the pending fuel.
class HeldFuel
{
  public:
    struct Order
    {
        PlayerId player{k_no_player};
        float litres{};
        double due{};
    };

    // The pending fuel as read now; the first reading is the baseline. A drop is fuel a tanker took
    // along, charged to the oldest orders first. Returns what each order lost.
    std::vector<Order> observe(float pending);
    // After the mod changed the pending fuel itself.
    void set_known(float pending) { m_known = pending; }
    void add(PlayerId player, float litres, double due);
    bool any_due(double now) const;
    // Orders due by now, capped together at what is still pending.
    std::vector<Order> take_due(double now, float pending);
    float total() const;
    std::size_t size() const { return m_orders.size(); }
    void clear()
    {
        m_orders.clear();
        m_known.reset();
    }

  private:
    std::vector<Order> m_orders;
    std::optional<float> m_known;
};

} // namespace gsscoop::core
