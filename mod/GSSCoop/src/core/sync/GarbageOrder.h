#pragma once
// The garbage truck ordered on the office PC (docs/systems/maintenance.md, "Implemented: the garbage truck
// order"). The host's game queues the truck and tells its quests; clients ask it to.
#include "core/protocol/ActionMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <optional>
#include <span>

namespace gsscoop::core
{

// No args. The host queues its truck and fires GlobalEventSubsystem.OnTrashTruckOrdered. Denied data: one
// byte, the GarbageCheck that refused it.
inline constexpr ActionId k_action_order_garbage = 190;

enum class GarbageCheck : std::uint8_t
{
    Ok,
    Queued, // already in AIManager.ComingVehicles
    OnRoad, // a truck is out on the map
    Failed, // the queue or the truck's class couldn't be used
};

// The game refuses a second order while a delivery is on its way ("Ordering is impossible - Delivery on
// the way").
GarbageCheck check_garbage_order(bool queued, bool on_road);
const char* garbage_check_text(GarbageCheck check);

Bytes encode_garbage_refusal(GarbageCheck check);
// Ok for empty or unreadable data.
GarbageCheck decode_garbage_refusal(std::span<const std::uint8_t> data);

// Client: one request at a time until the host answers or it times out.
class GarbageAsk
{
  public:
    static constexpr double k_timeout = 15.0;

    // False while an earlier request is still out.
    bool ask(double now);
    bool waiting(double now) const { return m_until && now < *m_until; }
    void done() { m_until.reset(); }

  private:
    std::optional<double> m_until;
};

} // namespace gsscoop::core
