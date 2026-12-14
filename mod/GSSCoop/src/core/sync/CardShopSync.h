#pragma once
// The pure part of the PC card shop (docs/systems/collectibles.md, "Card shop"). A client's order is paid
// once, by the host, from the shared wallet; the cards go to the buyer's own collection.
#include "core/protocol/ActionMessages.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

// Client: its player pressed Buy with collectible cards in the PC basket. Args: CardOrder. Denied data: one
// byte, the CardOrderRefusal. Accepted broadcasts ActionApplied with the order as charged.
inline constexpr ActionId k_action_buy_cards = 205;
inline constexpr std::size_t k_max_card_order = 32;
inline constexpr std::size_t k_max_card_class_path = 255;
inline constexpr std::int32_t k_max_card_order_cost = 1'000'000;
// The most the order list's delivery fee may add to the cards' own prices.
inline constexpr std::int32_t k_max_card_fee = 1'000;

struct CardOrder
{
    std::vector<std::string> cards; // one card class path per card in the basket
    std::int32_t cost{};            // what the buyer's game would charge for the basket

    static constexpr auto k_fields = std::tuple{&CardOrder::cards, &CardOrder::cost};
    bool valid() const;
};

Bytes encode_card_order(const CardOrder& order);
std::optional<CardOrder> decode_card_order(std::span<const std::uint8_t> data);

enum class CardOrderRefusal : std::uint8_t
{
    None,
    NoMoney,    // the shared wallet doesn't cover it
    NotACard,   // a class the host can't load as a collectible card
    WrongPrice, // the buyer's total doesn't match the host's prices
    NotPaid,    // the host's wallet couldn't be read or charged
};

const char* card_order_refusal_text(CardOrderRefusal why);
Bytes encode_card_order_refusal(CardOrderRefusal why);
// None for empty or unreadable data.
CardOrderRefusal decode_card_order_refusal(std::span<const std::uint8_t> data);

// UPC_OrderList::GetBasketCost for a basket of cards: each price is added and the running total cut to a
// whole number, and a total above 0 and under the threshold gets the delivery fee on top.
std::int32_t card_basket_cost(std::span<const float> prices, std::int32_t fee, std::int32_t threshold);
// UPC_OrderList::BuyCards buys only when the wallet holds more than the cost.
bool card_order_affordable(float wallet, std::int32_t cost);

struct CardOrderCheck
{
    CardOrderRefusal refusal{CardOrderRefusal::None};
    std::int32_t charge{}; // what to take from the wallet when not refused
};

// Host. prices: its own price for each card in the order, in order; nullopt for a class that isn't a card.
CardOrderCheck check_card_order(const CardOrder& order, std::span<const std::optional<float>> prices, float wallet);

// Client: one order out at a time. A Buy while one waits is dropped, and a lost answer frees it again.
class CardOrderWait
{
  public:
    static constexpr double k_timeout = 15.0;

    // false while another order waits
    bool start(double now);
    bool waiting(double now) const { return m_since && now - *m_since < k_timeout; }
    void done() { m_since.reset(); }

  private:
    std::optional<double> m_since;
};

} // namespace gsscoop::core
