#include "MapPurchase.h"

#include <cmath>

namespace gsscoop::core
{

BuyCheck check_buy(const MapOffer& offer, std::int32_t shop_level, float money)
{
    if (offer.map.empty() || offer.map == "None" || !offer.has_row || !std::isfinite(offer.price) || offer.price < 0.f)
    {
        return BuyCheck::Unknown;
    }
    if (offer.owned)
    {
        return BuyCheck::Owned;
    }
    if (!offer.next)
    {
        return BuyCheck::NotNext;
    }
    if (!offer.unlocked)
    {
        return BuyCheck::Locked;
    }
    if (shop_level < offer.min_level)
    {
        return BuyCheck::Level;
    }
    if (offer.blueprints > 0)
    {
        return BuyCheck::Blueprints;
    }
    if (!std::isfinite(money) || money < offer.price)
    {
        return BuyCheck::Money;
    }
    return BuyCheck::Ok;
}

const char* buy_check_text(BuyCheck check)
{
    switch (check)
    {
    case BuyCheck::Ok:
        return "it can be bought";
    case BuyCheck::Unknown:
        return "it has no price here";
    case BuyCheck::Owned:
        return "it is already bought";
    case BuyCheck::NotNext:
        return "it isn't the next one to unlock";
    case BuyCheck::Locked:
        return "its tag or DLC isn't unlocked";
    case BuyCheck::Level:
        return "the gas station level is too low";
    case BuyCheck::Blueprints:
        return "it needs building blueprint items";
    case BuyCheck::Money:
        return "there isn't enough money";
    }
    return "unknown";
}

bool PendingBuys::add(const std::string& map, double now)
{
    if (contains(map, now))
    {
        return false;
    }
    m_asked[map] = now + k_timeout;
    return true;
}

bool PendingBuys::contains(const std::string& map, double now) const
{
    const auto it = m_asked.find(map);
    return it != m_asked.end() && now < it->second;
}

} // namespace gsscoop::core
