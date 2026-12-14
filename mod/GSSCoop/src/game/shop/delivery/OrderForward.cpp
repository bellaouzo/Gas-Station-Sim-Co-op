#include "OrderForward.h"

#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "TruckParts.h"

#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "delivery";
// the pending order fills about a second after the order on the host (orders.md, probe 2)
constexpr double k_watch_time = 30.0;
constexpr double k_check_interval = 0.5;
// about a truck's drive in and unload
constexpr double k_hold_time = 90.0;
constexpr std::int32_t k_max_order = 100'000;

// UPC_OrderList.OrderBasket is TArray<FBasketItemStruct>.
const ArrayLayout k_basket{
    L"OrderBasket",
    0x68,
    {{L"ItemToAdd", 0x0, sizeof(RawSoftPtr)}, {L"Quantity", 0x28, 4}, {L"RestockAmount", 0x2C, 4}}};

std::string basket_text(UObject* order_list)
{
    const RawArray* basket = k_basket.array(order_list);
    if (!basket || !basket->data || basket->num <= 0 || basket->num > 1000)
    {
        return "empty or unreadable";
    }
    std::string out;
    for (std::int32_t i = 0; i < basket->num; ++i)
    {
        const std::uint8_t* line = k_basket.entry(*basket, i);
        const std::string item = narrow(soft_ptr_path(*reinterpret_cast<const RawSoftPtr*>(line)));
        out += std::format("{}{} x{} (restock {})", out.empty() ? "" : ", ", short_class_name(item),
                           *reinterpret_cast<const std::int32_t*>(line + 0x28),
                           *reinterpret_cast<const std::int32_t*>(line + 0x2C));
    }
    return out;
}

} // namespace

void OrderForward::start(core::Role role)
{
    stop();
    m_role = role;
}

void OrderForward::stop()
{
    m_singletons.clear();
    m_truck.clear();
    m_held.clear();
    m_baseline.clear();
    m_watching = false;
    m_forwarded = false;
}

std::string OrderForward::dump() const
{
    return m_held.size() ? std::format("{} client orders still wait in the pending order for a truck", m_held.size())
                         : std::string();
}

bool OrderForward::on_order(UObject* order_list, bool truck_on_road, double now)
{
    // No products: the button buys the basket's collectible cards instead (game/items/CardShop).
    if (const RawArray* basket = k_basket.array(order_list); basket && basket->num == 0)
    {
        return false;
    }
    if (truck_on_road)
    {
        log_info(k_system, "client order refused: the host's delivery truck is still on the road");
        return true;
    }
    UObject* pending = pending_order(game_state(now));
    m_baseline = read_counts(pending);
    m_watching = true;
    m_forwarded = false;
    m_watch_until = now + k_watch_time;
    log_info(k_system, std::format("client order: basket {}; pending order before it: {}{}", basket_text(order_list),
                                   describe(m_baseline), pending ? "" : " (ProductsInventory not found)"));
    return false;
}

void OrderForward::tick(SyncContext& ctx)
{
    if (m_check.waiting(ctx.now))
    {
        return;
    }
    m_check.wait(ctx.now);
    if (m_role == core::Role::Host)
    {
        m_truck.tick(game_state(ctx.now), ctx.now);
        deliver_due(ctx);
    }
    else if (m_watching)
    {
        watch(ctx);
    }
}

void OrderForward::watch(SyncContext& ctx)
{
    UObject* pending = pending_order(game_state(ctx.now));
    const core::StockCounts now_pending = read_counts(pending);
    const core::StockCounts added = core::gained(m_baseline, now_pending);
    if (pending && !added.empty())
    {
        remove_counts(pending, added);
        const core::StockCounts left = read_counts(pending);
        const core::StockCounts taken = core::gained(left, now_pending);
        m_baseline = left;
        if (!taken.empty())
        {
            m_forwarded = true;
            ctx.out.to_host(core::DeliveryOrderMsg{core::items_of(taken)});
            log_info(k_system, std::format("client order: {} taken out of this game's pending order and sent to "
                                           "the host",
                                           describe(taken)));
        }
    }
    if (ctx.now >= m_watch_until)
    {
        m_watching = false;
        if (!m_forwarded)
        {
            log_warn(k_system, "client order: nothing reached this game's pending order (ProductsInventory) within "
                               "30 s; the order was refused, or its goods only appear with a truck");
        }
    }
}

void OrderForward::on_forwarded(SyncContext& ctx, core::PlayerId from, const core::DeliveryOrderMsg& msg)
{
    const core::StockCounts items = core::counts_of(msg.items);
    if (core::total(items) <= 0 || core::total(items) > k_max_order)
    {
        return;
    }
    UObject* pending = pending_order(game_state(ctx.now));
    if (pending && add_counts(pending, items))
    {
        m_held.add(from, items, ctx.now + k_hold_time);
        log_info(k_system, std::format("player {} ordered {}: added to the pending order for the next truck; "
                                       "into the warehouse in {:.0f} s if no truck takes it",
                                       from, describe(items), k_hold_time));
        m_truck.want();
        return;
    }
    log_warn(k_system, std::format("player {} ordered {}: no pending order to add it to here", from, describe(items)));
    to_warehouse(from, items, nullptr);
}

void OrderForward::deliver_due(SyncContext& ctx)
{
    const auto due = m_held.take_due(ctx.now);
    if (due.empty())
    {
        return;
    }
    UObject* pending = pending_order(game_state(ctx.now));
    if (!pending)
    {
        for (const auto& order : due)
        {
            m_held.add(order.player, order.items, ctx.now + k_check_interval * 10);
        }
        return;
    }
    for (const auto& order : due)
    {
        const core::StockCounts left = core::overlap(order.items, read_counts(pending));
        if (left.empty())
        {
            log_info(k_system,
                     std::format("player {}'s order {} left with a truck", order.player, describe(order.items)));
            continue;
        }
        log_warn(k_system, std::format("player {}'s order {} still pending after {:.0f} s: {}", order.player,
                                       describe(left), k_hold_time, m_truck.status(ctx.now)));
        to_warehouse(order.player, left, pending);
    }
    if (read_counts(pending).empty())
    {
        m_truck.cancel(game_state(ctx.now));
    }
}

// One item at a time, and out of the pending order only once it is in the warehouse, so nothing is lost
// or doubled when one fails.
void OrderForward::to_warehouse(core::PlayerId player, const core::StockCounts& items, UObject* pending)
{
    UObject* warehouse = find_warehouse();
    core::StockCounts moved;
    core::StockCounts failed;
    for (const auto& [item, amount] : items)
    {
        const core::StockCounts one{{item, amount}};
        if (warehouse && add_counts(warehouse, one))
        {
            if (pending)
            {
                remove_counts(pending, one);
            }
            moved[item] = amount;
        }
        else
        {
            failed[item] = amount;
        }
    }
    log_info(k_system, std::format("player {}'s order: {} went straight into the warehouse", player, describe(moved)));
    if (!failed.empty())
    {
        log_error(k_system, std::format("player {}'s order: could not put {} into the warehouse{}", player,
                                        describe(failed), pending ? "; it stays in the pending order" : ""));
    }
}

} // namespace gsscoop::game
