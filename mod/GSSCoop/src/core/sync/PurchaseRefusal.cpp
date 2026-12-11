#include "PurchaseRefusal.h"

namespace gsscoop::core
{

Bytes encode_refusal(Refusal why)
{
    return Bytes{static_cast<std::uint8_t>(why)};
}

Refusal decode_refusal(std::span<const std::uint8_t> data)
{
    if (data.size() != 1 || data[0] > static_cast<std::uint8_t>(Refusal::ContractPoints))
    {
        return Refusal::Other;
    }
    return static_cast<Refusal>(data[0]);
}

Refusal refusal_of(BuyCheck check)
{
    switch (check)
    {
    case BuyCheck::Money:
        return Refusal::Money;
    case BuyCheck::Owned:
        return Refusal::Owned;
    case BuyCheck::NotNext:
        return Refusal::NotNext;
    case BuyCheck::Locked:
        return Refusal::Locked;
    case BuyCheck::Level:
        return Refusal::StationLevel;
    case BuyCheck::Blueprints:
        return Refusal::Items;
    default:
        return Refusal::Other;
    }
}

Refusal refusal_of(const UnlockConditions& met)
{
    if (!met.money)
    {
        return Refusal::Money;
    }
    if (!met.quest)
    {
        return Refusal::Quest;
    }
    if (!met.building_level)
    {
        return Refusal::BuildingLevel;
    }
    if (!met.items)
    {
        return Refusal::Items;
    }
    if (!met.contract_points)
    {
        return Refusal::ContractPoints;
    }
    return Refusal::Other;
}

std::string refusal_text(ActionStatus status, Refusal why, bool reported)
{
    if (status == ActionStatus::Accepted)
    {
        return {};
    }
    if (status == ActionStatus::TimedOut)
    {
        return reported ? "The host didn't answer, so the others may not see your purchase."
                        : "The host didn't answer, so nothing was bought.";
    }
    switch (why)
    {
    case Refusal::Money:
        return "Not enough money.";
    case Refusal::Owned:
        return reported ? "The host already had that, so it may have been paid twice." : "That's already bought.";
    case Refusal::NotNext:
        return "Buy the one before it first.";
    case Refusal::Locked:
        return "That isn't unlocked yet.";
    case Refusal::StationLevel:
        return "Your gas station level is too low.";
    case Refusal::BuildingLevel:
        return "A building needs a higher level first.";
    case Refusal::Quest:
        return "Finish the quest it needs first.";
    case Refusal::Items:
        return "The items it needs are missing.";
    case Refusal::ContractPoints:
        return "Not enough contract points.";
    case Refusal::Other:
        break;
    }
    return reported ? "The host couldn't add your purchase, so the others may not see it."
                    : "The host couldn't make that purchase.";
}

} // namespace gsscoop::core
