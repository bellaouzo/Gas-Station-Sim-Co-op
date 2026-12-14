#include "CardShopSync.h"

#include "core/Bytes.h"
#include "core/protocol/Fields.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{

bool CardOrder::valid() const
{
    return !cards.empty() && cards.size() <= k_max_card_order && cost >= 0 && cost <= k_max_card_order_cost &&
           std::all_of(cards.begin(), cards.end(),
                       [](const std::string& c) { return !c.empty() && c.size() <= k_max_card_class_path; });
}

Bytes encode_card_order(const CardOrder& order)
{
    ByteWriter w;
    write(w, order);
    return w.take();
}

std::optional<CardOrder> decode_card_order(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    CardOrder order;
    if (!read(r, order) || !r.ok() || !r.at_end())
    {
        return std::nullopt;
    }
    return order;
}

const char* card_order_refusal_text(CardOrderRefusal why)
{
    switch (why)
    {
    case CardOrderRefusal::None:
        return "no reason given";
    case CardOrderRefusal::NoMoney:
        return "not enough money";
    case CardOrderRefusal::NotACard:
        return "a card the host doesn't know";
    case CardOrderRefusal::WrongPrice:
        return "the prices don't match the host's";
    case CardOrderRefusal::NotPaid:
        return "the host's wallet couldn't be charged";
    }
    return "unknown reason";
}

Bytes encode_card_order_refusal(CardOrderRefusal why)
{
    ByteWriter w;
    w.u8(static_cast<std::uint8_t>(why));
    return w.take();
}

CardOrderRefusal decode_card_order_refusal(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const std::uint8_t why = r.u8();
    if (!r.ok() || why > static_cast<std::uint8_t>(CardOrderRefusal::NotPaid))
    {
        return CardOrderRefusal::None;
    }
    return static_cast<CardOrderRefusal>(why);
}

std::int32_t card_basket_cost(std::span<const float> prices, std::int32_t fee, std::int32_t threshold)
{
    std::int32_t total = 0;
    for (const float price : prices)
    {
        const float sum = static_cast<float>(total) + price;
        if (!std::isfinite(sum) || std::fabs(sum) > static_cast<float>(k_max_card_order_cost))
        {
            return -1;
        }
        total = static_cast<std::int32_t>(sum);
    }
    if (total > 0 && total < threshold)
    {
        total += fee;
    }
    return total;
}

bool card_order_affordable(float wallet, std::int32_t cost)
{
    return std::isfinite(wallet) && wallet > static_cast<float>(cost);
}

CardOrderCheck check_card_order(const CardOrder& order, std::span<const std::optional<float>> prices, float wallet)
{
    if (prices.size() != order.cards.size() ||
        std::any_of(prices.begin(), prices.end(), [](const std::optional<float>& p) { return !p; }))
    {
        return {CardOrderRefusal::NotACard, 0};
    }
    std::vector<float> own;
    own.reserve(prices.size());
    for (const auto& price : prices)
    {
        own.push_back(*price);
    }
    const std::int32_t cards_only = card_basket_cost(own, 0, 0);
    if (cards_only < 0 || order.cost < cards_only || order.cost > cards_only + k_max_card_fee)
    {
        return {CardOrderRefusal::WrongPrice, 0};
    }
    if (!card_order_affordable(wallet, order.cost))
    {
        return {CardOrderRefusal::NoMoney, 0};
    }
    return {CardOrderRefusal::None, order.cost};
}

bool CardOrderWait::start(double now)
{
    if (waiting(now))
    {
        return false;
    }
    m_since = now;
    return true;
}

} // namespace gsscoop::core
