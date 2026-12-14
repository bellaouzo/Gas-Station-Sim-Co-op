#include "CardShop.h"

#include "game/customers/TrunkContents.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"

#include <cstdint>
#include <cstring>
#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "items";
// The PC basket's Buy button, for products and cards alike (docs/systems/collectibles.md, "Card shop").
constexpr const char* k_buy = "/Script/GSS2.PC_OrderList:TryOrderProducts";
constexpr const wchar_t* k_card_class = L"CollectibleCard";
constexpr const wchar_t* k_shop_widget = L"PC_Supply_Cards_WBP_C";
// EEconomyDetailedYieldType::CARDS and EEconomyGeneralYieldType::NOT_RELEVANT, as UPC_OrderList::BuyCards
// passes them to AddMoney.
constexpr std::uint8_t k_yield_cards = 11;
constexpr std::uint8_t k_general_not_relevant = 2;

// FCollectibleCardStruct: FCollectibleStruct (Price at 0x28, the card's TSoftClassPtr at 0x60), then the
// card's values.
constexpr std::size_t k_card_size = 0x98;
constexpr std::size_t k_card_price = 0x28;
constexpr std::size_t k_card_soft_class = 0x60;

struct CardBytes
{
    std::uint8_t bytes[k_card_size];
};

const ArrayLayout k_products{L"OrderBasket", 0x68};
const ArrayLayout k_cards{
    L"OrderCards", k_card_size, {{L"CollectibleStruct", 0x0, 0x90}, {L"CollectibleCardsValuesStruct", 0x90, 0x4}}};
const Prop<std::int32_t> k_fee{L"DeliveryCost"};
const Prop<std::int32_t> k_fee_threshold{L"DeliveryTreshold"};
const Prop<CardBytes> k_card_struct{L"CollectibleCardStruct", {{L"CollectibleStruct", 0x0, 0x90}}};
const LayoutTable k_layout{"card shop",
                           {{L"/Script/GSS2.PC_OrderList", {&k_products, &k_cards, &k_fee, &k_fee_threshold}},
                            {L"/Script/CollectibleItems.CollectibleCard", {&k_card_struct}}}};

struct Basket
{
    std::vector<std::string> cards;
    std::vector<float> prices;
};

std::string card_class_at(const std::uint8_t* card)
{
    return narrow(soft_ptr_path(*reinterpret_cast<const RawSoftPtr*>(card + k_card_soft_class)));
}

std::optional<Basket> read_basket(UObject* order_list)
{
    const RawArray* cards = k_cards.array(order_list);
    if (!cards || !cards->data || cards->num <= 0 || static_cast<std::size_t>(cards->num) > core::k_max_card_order)
    {
        return std::nullopt;
    }
    Basket out;
    for (std::int32_t i = 0; i < cards->num; ++i)
    {
        const std::uint8_t* card = k_cards.entry(*cards, i);
        std::string cls = card_class_at(card);
        if (cls.empty() || cls == "None" || cls.size() > core::k_max_card_class_path)
        {
            return std::nullopt;
        }
        float price{};
        std::memcpy(&price, card + k_card_price, sizeof(price));
        out.cards.push_back(std::move(cls));
        out.prices.push_back(price);
    }
    return out;
}

bool live_object(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) &&
           !obj->HasAnyFlags(RF_ClassDefaultObject) && !obj->HasAnyFlags(RF_ArchetypeObject);
}

std::string cards_text(std::size_t n)
{
    return n == 1 ? "a collectible card" : std::format("{} collectible cards", n);
}

std::string names(const std::vector<std::string>& cards)
{
    std::string out;
    for (const std::string& card : cards)
    {
        out += (out.empty() ? "" : ", ") + short_class_name(card);
    }
    return out;
}

} // namespace

void CardShop::install(HookRegistry& hooks)
{
    hooks.block(k_buy, k_system, [this](HookCall& call) { return on_buy(call); });
    m_actions.handle(core::k_action_buy_cards,
                     [this](core::PlayerId from, core::NetId, auto args) { return on_order(from, args); });
    m_actions.listen(core::k_action_buy_cards, [this](const core::ActionAppliedMsg& a) { on_applied(a); });
}

void CardShop::start(core::Role role, double now)
{
    stop();
    m_role = role;
    m_running = check_layout(k_system, k_layout);
    m_now = now;
}

void CardShop::stop()
{
    m_running = false;
    m_active = false;
    m_to_send.reset();
    m_answers.clear();
    m_grants.clear();
    m_prices.clear();
    m_wait.done();
    m_order_list = FWeakObjectPtr();
    m_me = core::k_no_player;
    m_bought = 0;
}

void CardShop::tick(SyncContext& ctx, bool active)
{
    m_now = ctx.now;
    m_active = m_running && active;
    m_me = ctx.session.local_id();
    if (!m_active)
    {
        return;
    }
    for (const Answer& answer : std::exchange(m_answers, {}))
    {
        finish(answer);
    }
    send(ctx);
}

bool CardShop::on_buy(HookCall& call)
{
    UObject* list = call.self();
    if (!m_active || m_role != core::Role::Client || !list)
    {
        return false;
    }
    // The game buys the basket's cards only when it holds no products (UPC_OrderList::TryOrderProducts).
    const RawArray* products = k_products.array(list);
    const RawArray* cards = k_cards.array(list);
    if (!products || products->num != 0 || !cards || cards->num <= 0)
    {
        return false;
    }
    const auto basket = read_basket(list);
    const std::int32_t cost = basket ? core::card_basket_cost(basket->prices, k_fee.get(list).value_or(0),
                                                              k_fee_threshold.get(list).value_or(0))
                                     : -1;
    const auto money = m_wallet.read(m_now);
    if (!basket || cost < 0 || !money)
    {
        log_warn(k_system, std::format("this player bought {} card(s) on the PC, but the basket or the wallet can't "
                                       "be read; the purchase runs in this game only",
                                       cards->num));
        return false;
    }
    if (!core::card_order_affordable(*money, cost))
    {
        log_info(k_system,
                 std::format("card order for ${} with ${} in the wallet; the game refuses it here", cost, *money));
        return false;
    }
    if (!m_wait.start(m_now))
    {
        log_info(k_system, "Buy pressed again while a card order waits for the host; ignored");
        return true;
    }
    m_to_send = core::CardOrder{basket->cards, cost};
    m_order_list = FWeakObjectPtr(list);
    log_info(k_system, std::format("this player ordered {} for ${} on the PC: {}; asking the host",
                                   cards_text(basket->cards.size()), cost, names(basket->cards)));
    return true;
}

void CardShop::send(SyncContext& ctx)
{
    if (!m_to_send)
    {
        return;
    }
    core::CardOrder order = std::move(*m_to_send);
    m_to_send.reset();
    core::Bytes args = core::encode_card_order(order);
    m_actions.request(ctx, core::k_action_buy_cards, core::k_no_entity, std::move(args),
                      [this, order](const core::ActionOutcome& outcome) {
                          m_answers.push_back(
                              Answer{order, outcome.status, core::decode_card_order_refusal(outcome.data)});
                      });
}

void CardShop::finish(const Answer& answer)
{
    m_wait.done();
    const std::string what = cards_text(answer.order.cards.size());
    switch (answer.status)
    {
    case core::ActionStatus::Accepted:
        give_here(answer.order);
        return;
    case core::ActionStatus::TimedOut:
        log_warn(k_system, std::format("the host didn't answer the order for {}; nothing was bought", what));
        m_notices.add("The host didn't answer: the cards weren't bought", core::ToastKind::Warning);
        return;
    case core::ActionStatus::Denied:
        log_info(k_system,
                 std::format("the host refused the order for {}: {}", what, core::card_order_refusal_text(answer.why)));
        m_notices.add(answer.why == core::CardOrderRefusal::NoMoney ? "Not enough money for those cards"
                                                                    : "The host refused the card order",
                      core::ToastKind::Warning);
        return;
    default:
        log_warn(k_system, std::format("the host couldn't take the order for {} (status {})", what,
                                       static_cast<int>(answer.status)));
        m_notices.add("The host couldn't take the card order", core::ToastKind::Warning);
        return;
    }
}

// What UPC_OrderList::BuyCards does once it has paid: each card into the player's collection, the basket
// emptied, and the shop's cards drawn again so the new ones show as owned.
void CardShop::give_here(const core::CardOrder& order)
{
    UObject* character = m_local.character(m_now);
    UObject* collection = character ? field_object(character, STR("CollectiblesItemsInventory")) : nullptr;
    std::vector<core::TrunkItem> items;
    for (const std::string& card : order.cards)
    {
        items.push_back(core::TrunkItem{card, 1});
    }
    const std::size_t given = give_cards(collection, items, m_classes);
    m_bought += given;
    take_from_basket(order.cards);
    std::vector<UObject*> shops;
    find_all_of(k_shop_widget, shops);
    for (UObject* shop : shops)
    {
        if (live_object(shop))
        {
            FunctionCall(shop, STR("RefreshCards")).invoke();
        }
    }
    log_info(k_system, std::format("the host sold this player {} for ${}; {} went into the collection",
                                   cards_text(order.cards.size()), order.cost, given));
    if (given < order.cards.size())
    {
        log_warn(k_system, "some bought cards could not be added here; the host's record gives them back on the "
                           "next join");
    }
    m_notices.add(std::format("Bought {}", cards_text(order.cards.size())));
}

void CardShop::take_from_basket(const std::vector<std::string>& cards)
{
    UObject* list = m_order_list.Get();
    if (!live_object(list))
    {
        return;
    }
    for (const std::string& card : cards)
    {
        const RawArray* basket = k_cards.array(list);
        if (!basket || !basket->data)
        {
            return;
        }
        for (std::int32_t i = 0; i < basket->num; ++i)
        {
            const std::uint8_t* entry = k_cards.entry(*basket, i);
            if (card_class_at(entry) != card)
            {
                continue;
            }
            // RemoveCard copies its argument and frees the basket's own entry, so a byte copy is enough here.
            CardBytes copy;
            std::memcpy(copy.bytes, entry, k_card_size);
            FunctionCall remove(list, STR("RemoveCard"));
            if (!(remove.set<CardBytes>("CardStruct", copy) && remove.invoke()))
            {
                log_warn(k_system, "could not take a bought card out of the PC basket (PC_OrderList:RemoveCard)");
                return;
            }
            break;
        }
    }
}

void CardShop::on_applied(const core::ActionAppliedMsg& applied)
{
    if (!m_active || applied.by == m_me)
    {
        return;
    }
    const auto order = core::decode_card_order(applied.data);
    if (order)
    {
        m_notices.add(std::format("Another player bought {}", cards_text(order->cards.size())));
    }
}

core::ActionReply CardShop::on_order(core::PlayerId from, std::span<const std::uint8_t> args)
{
    const auto order = core::decode_card_order(args);
    if (!order)
    {
        return {core::ActionStatus::BadArgs, {}, std::nullopt};
    }
    const std::string what = cards_text(order->cards.size());
    const auto refuse = [&](core::CardOrderRefusal why) {
        log_info(k_system, std::format("player {} ordered {} for ${}; refused: {}", from, what, order->cost,
                                       core::card_order_refusal_text(why)));
        return core::ActionReply{core::ActionStatus::Denied, core::encode_card_order_refusal(why), std::nullopt};
    };
    if (!m_running || m_role != core::Role::Host)
    {
        return refuse(core::CardOrderRefusal::None);
    }
    std::vector<std::optional<float>> prices;
    for (const std::string& card : order->cards)
    {
        prices.push_back(price_of(card));
    }
    const auto money = m_wallet.read(m_now);
    if (!money)
    {
        return refuse(core::CardOrderRefusal::NotPaid);
    }
    const core::CardOrderCheck check = core::check_card_order(*order, prices, *money);
    if (check.refusal != core::CardOrderRefusal::None)
    {
        return refuse(check.refusal);
    }
    if (!pay(check.charge, order->cards.size()))
    {
        return refuse(core::CardOrderRefusal::NotPaid);
    }
    std::vector<core::TrunkItem> items;
    for (const std::string& card : order->cards)
    {
        items.push_back(core::TrunkItem{card, 1});
    }
    m_grants.emplace_back(from, std::move(items));
    m_bought += order->cards.size();
    log_info(k_system, std::format("player {} bought {} on the PC for ${} from the shared wallet: {}", from, what,
                                   check.charge, names(order->cards)));
    m_notices.add(std::format("Another player bought {}", what));
    return {core::ActionStatus::Accepted, {}, core::encode_card_order(core::CardOrder{order->cards, check.charge})};
}

std::optional<float> CardShop::price_of(const std::string& card_class)
{
    if (const auto it = m_prices.find(card_class); it != m_prices.end())
    {
        return it->second;
    }
    std::optional<float> price;
    const auto dot = card_class.rfind('.');
    if (m_classes.load_class(card_class) && dot != std::string::npos)
    {
        const std::string cdo_path = card_class.substr(0, dot + 1) + "Default__" + card_class.substr(dot + 1);
        UObject* cdo = find_object_as<UObject>(widen(cdo_path));
        const CardBytes* card = cdo && is_a(cdo, k_card_class) ? k_card_struct.ptr(cdo) : nullptr;
        if (card)
        {
            float value{};
            std::memcpy(&value, card->bytes + k_card_price, sizeof(value));
            price = value;
        }
    }
    if (!price)
    {
        log_warn(k_system, std::format("{} isn't a collectible card class here", card_class));
    }
    m_prices[card_class] = price;
    return price;
}

bool CardShop::pay(std::int32_t charge, std::size_t cards)
{
    FunctionCall call(m_wallet.player_state(m_now), STR("AddMoney"));
    return call.set<std::uint8_t>("DetailedYieldType", k_yield_cards) &&
           call.set<float>("Quantity", static_cast<float>(cards)) &&
           call.set<float>("money", -static_cast<float>(charge)) && call.set<bool>("bTrackEconomy", true) &&
           call.set<std::uint8_t>("MoneyType", 0) &&
           call.set<std::uint8_t>("ForcedYieldType", k_general_not_relevant) && call.invoke();
}

std::string CardShop::dump() const
{
    if (m_bought == 0 && !m_wait.waiting(m_now))
    {
        return {};
    }
    return std::format("card shop: {} card(s) bought through the host{}", m_bought,
                       m_wait.waiting(m_now) ? ", an order waits for the host" : "");
}

} // namespace gsscoop::game
