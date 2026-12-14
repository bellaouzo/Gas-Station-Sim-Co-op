#pragma once
// The station painting service ordered on the office PC (docs/systems/services.md, "Station painting
// service"). The host's game charges for it and queues the painters' truck; clients ask it to.
#include "core/protocol/ActionMessages.h"
#include "core/sync/GarbageOrder.h"
#include "core/Types.h"

#include <cstdint>
#include <optional>
#include <span>

namespace gsscoop::core
{

// Args: u8 paid. 0 when the client's own order was skipped, so the host charges the shared wallet; 1
// when the client's game already charged it (the gamepad's order), so the host doesn't. Denied data: one
// byte, the PaintingCheck that refused it. A paid order that is refused is refunded by the host.
inline constexpr ActionId k_action_order_painting = 202;

// What UPC_PaintingTab::NativeConstruct sets RepaintCost to, by the station's level
// (CentralShop.CurrentActorLevel): 500 up to level 5, then 100 for each level above the first.
float repaint_cost(std::int32_t station_level);

enum class PaintingCheck : std::uint8_t
{
    Ok,
    Queued,  // already in AIManager.ComingVehicles
    OnRoad,  // the painters' truck is out on the map
    NoMoney, // the shared wallet holds less than the cost
    Failed,  // the queue, the truck's class or the wallet couldn't be used
};

// The game refuses an order while the painters are on their way, and one it can't pay for. A paid order
// was already charged, so the wallet isn't checked again.
PaintingCheck check_painting_order(bool queued, bool on_road, float money, float cost, bool paid);
const char* painting_check_text(PaintingCheck check);

Bytes encode_painting_args(bool paid);
std::optional<bool> decode_painting_args(std::span<const std::uint8_t> args);
Bytes encode_painting_refusal(PaintingCheck check);
// Ok for empty or unreadable data.
PaintingCheck decode_painting_refusal(std::span<const std::uint8_t> data);

// Client: one request at a time, as for the garbage truck.
using PaintingAsk = GarbageAsk;

} // namespace gsscoop::core
