#pragma once
// Why the host refused a purchase (actions 10 to 12, 70 and 71), sent as a denied ActionResult's data, and
// what the buyer is told.
#include "core/protocol/ActionMessages.h"
#include "MapPurchase.h"

#include <cstdint>
#include <span>
#include <string>

namespace gsscoop::core
{

enum class Refusal : std::uint8_t
{
    Other = 0,
    Money = 1,
    Owned = 2,
    NotNext = 3,
    Locked = 4,
    StationLevel = 5,
    BuildingLevel = 6,
    Quest = 7,
    Items = 8,
    ContractPoints = 9,
};

Bytes encode_refusal(Refusal why);
// Other for empty data, extra bytes or an unknown code.
Refusal decode_refusal(std::span<const std::uint8_t> data);

Refusal refusal_of(BuyCheck check);

// The conditions the tech tree's CheckUnlockCost reports.
struct UnlockConditions
{
    bool money{};
    bool quest{};
    bool building_level{};
    bool items{};
    bool contract_points{};
};
// The first condition that failed, or Other.
Refusal refusal_of(const UnlockConditions& met);

// The buyer's message; empty when accepted. `reported`: the buyer's own game already made the purchase.
std::string refusal_text(ActionStatus status, Refusal why, bool reported);

} // namespace gsscoop::core
