#include "WarehouseShare.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"

#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_poll_interval = 0.5;
constexpr double k_search_interval = 2.0;
constexpr core::NetId k_store = 1; // StockReplica key; there is one warehouse

// UInventoryComponent.Slots is TArray<FSlotStruct> (0x78 bytes): ItemClass soft pointer at 0, QuantityItem at 0x28.
constexpr std::size_t k_slot_stride = 0x78;
constexpr std::size_t k_slot_quantity = 0x28;

std::int32_t amount_of(const core::StockCounts& counts, const std::string& item)
{
    const auto it = counts.find(item);
    return it == counts.end() ? 0 : it->second;
}

core::StockCounts to_counts(const std::vector<core::ShelfItem>& items)
{
    core::StockCounts out;
    for (const auto& it : items)
    {
        out[it.item] = it.amount;
    }
    return out;
}

} // namespace

void WarehouseShare::routes(SyncRouter& router)
{
    router.on<core::WarehouseDeltaMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::WarehouseDeltaMsg& m) { on_delta(ctx, from, m); });
    router.on<core::WarehouseContentsMsg>(
        [this](SyncContext&, core::PlayerId, const core::WarehouseContentsMsg& m) { on_contents(m); });
    router.on<core::WarehouseStockMsg>(
        [this](SyncContext&, core::PlayerId, const core::WarehouseStockMsg& m) { on_stock(m); });
}

void WarehouseShare::start(SyncContext& ctx)
{
    m_role = ctx.role;
    m_running = true;
    m_next_poll = 0.0;
    m_stock.reset();
    m_expected.clear();
    m_owed.clear();
}

void WarehouseShare::stop()
{
    m_running = false;
    m_stock.reset();
    m_expected.clear();
    m_owed.clear();
}

std::string WarehouseShare::dump() const
{
    return m_stock.waiting() ? std::string("warehouse counts from the host never applied") : "";
}

UObject* WarehouseShare::inventory(double now)
{
    if (UObject* cached = m_inventory.Get(); cached && !cached->IsUnreachable())
    {
        return cached;
    }
    if (now < m_next_search)
    {
        return nullptr;
    }
    m_next_search = now + k_search_interval;
    UObject* inv = find_warehouse_inventory();
    if (!inv)
    {
        return nullptr;
    }
    m_inventory = FWeakObjectPtr(inv);
    if (!std::exchange(m_owner_logged, true))
    {
        UObject* outer = inv->GetOuterPrivate();
        log_info("warehouse", std::format("warehouse inventory is {} on {}", narrow(inv->GetName()),
                                          outer ? narrow(outer->GetFullName()) : std::string("?")));
    }
    return inv;
}

UObject* find_warehouse_inventory()
{
    // The warehouse racks show this inventory and redraw when it changes, so they lead to it without
    // knowing which object owns it.
    std::vector<UObject*> racks;
    UObjectGlobals::FindAllOf(STR("MagazineShelf_C"), racks);
    for (UObject* rack : racks)
    {
        if (!rack || rack->HasAnyFlags(RF_ClassDefaultObject))
        {
            continue;
        }
        auto** inv = rack->GetValuePtrByPropertyNameInChain<UObject*>(STR("Inventory"));
        if (inv && *inv && !(*inv)->IsUnreachable())
        {
            return *inv;
        }
    }
    return nullptr;
}

core::StockCounts WarehouseShare::read(UObject* inv)
{
    return inventory_counts(inv);
}

core::StockCounts inventory_counts(UObject* inv)
{
    core::StockCounts counts;
    const auto* slots = inv ? inv->GetValuePtrByPropertyNameInChain<RawArray>(STR("Slots")) : nullptr;
    if (!slots || !slots->data || slots->num <= 0 || slots->num > 10000)
    {
        return counts;
    }
    for (std::int32_t i = 0; i < slots->num; ++i)
    {
        const std::uint8_t* slot = slots->data + i * k_slot_stride;
        const auto& soft = *reinterpret_cast<const RawSoftPtr*>(slot);
        const auto quantity = *reinterpret_cast<const std::int32_t*>(slot + k_slot_quantity);
        const std::string path = narrow(soft_ptr_path(soft));
        if (quantity > 0 && !path.empty() && path != "None")
        {
            counts[path] += quantity;
        }
    }
    return counts;
}

std::optional<std::int32_t> WarehouseShare::set_amount(UObject* inv, const std::string& item, std::int32_t target)
{
    const std::int32_t have = amount_of(read(inv), item);
    const std::int32_t diff = target - have;
    if (diff != 0)
    {
        FunctionCall call(inv, diff > 0 ? STR("AddSoftItem") : STR("RemoveSoftItem"));
        const bool ok = call.set<RawSoftPtr>("ItemSoftClass", soft_ptr(widen(item))) &&
                        call.set<std::int32_t>("Quantity", diff > 0 ? diff : -diff) &&
                        (diff < 0 || call.set<bool>("IgnoreLimit", true)) && call.invoke();
        if (!ok)
        {
            if (m_failed_logged.insert(item).second)
            {
                log_error("warehouse", std::format("could not change {} in the warehouse: AddSoftItem or "
                                                   "RemoveSoftItem is missing or has other parameters; retrying",
                                                   item));
            }
            return std::nullopt;
        }
    }
    return amount_of(read(inv), item);
}

void WarehouseShare::tick(SyncContext& ctx)
{
    const double now = ctx.now;
    if (!m_running || (now < m_next_poll && !m_stock.has_fresh()))
    {
        return;
    }
    m_next_poll = now + k_poll_interval;
    const auto due = m_stock.take_due(true);
    UObject* inv = inventory(now);
    if (!inv)
    {
        return;
    }
    if (!due.empty())
    {
        // kept and retried if an item couldn't be set, like shelves
        const auto set = [&](const std::string& item, std::int32_t target) { return set_amount(inv, item, target); };
        send_deltas(ctx, m_stock.apply(k_store, read(inv), set).local);
    }
    answer_owed(ctx, inv);
    auto changes = m_stock.observe(k_store, read(inv));
    if (m_role != core::Role::Host)
    {
        send_deltas(ctx, std::move(changes));
        return;
    }
    for (const auto& change : changes)
    {
        ctx.out.broadcast(core::WarehouseStockMsg{change.item, change.amount});
    }
}

void WarehouseShare::send_deltas(SyncContext& ctx, std::vector<core::StockChange> changes)
{
    const core::StockCounts kept = m_expected.absorb(changes);
    for (const auto& [item, amount] : kept)
    {
        log_info("warehouse",
                 std::format("+{} {} came from a delivery pallet the host counts itself; not sent", amount, item));
    }
    for (const auto& change : changes)
    {
        ctx.out.to_host(core::WarehouseDeltaMsg{change.item, change.delta});
    }
}

void WarehouseShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    UObject* inv = m_running ? inventory(ctx.now) : nullptr;
    if (!inv)
    {
        return;
    }
    core::WarehouseContentsMsg msg;
    for (const auto& [item, amount] : read(inv))
    {
        msg.items.push_back(core::ShelfItem{item, amount});
    }
    ctx.out.to_player(id, msg);
}

// The sender has already changed its own copy, so a delta that can't be applied is answered with the host's
// count to put it back.
void WarehouseShare::on_delta(SyncContext& ctx, core::PlayerId from, const core::WarehouseDeltaMsg& d)
{
    if (!m_running)
    {
        return;
    }
    UObject* inv = inventory(ctx.now);
    if (!inv)
    {
        m_owed.emplace(from, d.item);
        return;
    }
    const std::int32_t target = core::StockReplica::target(amount_of(read(inv), d.item), d.delta);
    if (const auto actual = set_amount(inv, d.item, target))
    {
        m_stock.set_known(k_store, d.item, *actual);
        ctx.out.broadcast(core::WarehouseStockMsg{d.item, *actual});
    }
    else
    {
        ctx.out.to_player(from, core::WarehouseStockMsg{d.item, amount_of(read(inv), d.item)});
    }
}

void WarehouseShare::answer_owed(SyncContext& ctx, UObject* inv)
{
    if (m_owed.empty())
    {
        return;
    }
    const auto counts = read(inv);
    for (const auto& [player, item] : std::exchange(m_owed, {}))
    {
        ctx.out.to_player(player, core::WarehouseStockMsg{item, amount_of(counts, item)});
    }
}

void WarehouseShare::on_contents(const core::WarehouseContentsMsg& contents)
{
    if (m_running)
    {
        m_stock.set_contents(k_store, to_counts(contents.items));
    }
}

void WarehouseShare::on_stock(const core::WarehouseStockMsg& stock)
{
    if (m_running)
    {
        m_stock.set_stock(k_store, stock.item, stock.amount);
    }
}

} // namespace gsscoop::game
