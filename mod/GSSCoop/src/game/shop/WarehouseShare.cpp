#include "WarehouseShare.h"

#include "core/DumpText.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <cstdint>
#include <cstring>
#include <format>
#include <unordered_map>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "warehouse";
constexpr auto k_cat = core::LogCat::Warehouse;
constexpr core::NetId k_store = 1; // StockReplica key; there is one warehouse
constexpr std::size_t k_slot_quantity = 0x28;

// UInventoryComponent.Slots is TArray<FSlotStruct>: ItemClass soft pointer at 0, QuantityItem at 0x28.
const ArrayLayout k_slots{
    L"Slots", 0x78, {{L"ItemClass", 0x0, sizeof(RawSoftPtr)}, {L"QuantityItem", k_slot_quantity, 4}}};
const Prop<UObject*> k_rack_inventory{L"Inventory"};
const LayoutTable k_layout{"warehouse sharing",
                           {{L"/Script/GSS2.InventoryComponent", {&k_slots}},
                            {L"/Game/Blueprints/Buildings/MagazineShelf.MagazineShelf_C", {&k_rack_inventory}}}};

std::int32_t amount_of(const core::StockCounts& counts, const std::string& item)
{
    const auto it = counts.find(item);
    return it == counts.end() ? 0 : it->second;
}

// The item class path of a slot. Names are never freed or renumbered, so the text of each is built once.
const std::string& slot_path(const RawSoftPtr& soft)
{
    static std::unordered_map<std::uint64_t, std::string> paths;
    std::uint64_t name = 0;
    std::memcpy(&name, soft.asset_path, sizeof(name));
    const auto [it, added] = paths.try_emplace(name);
    if (added)
    {
        it->second = narrow(soft_ptr_path(soft));
    }
    return it->second;
}

template <class F> void each_slot(UObject* inv, F&& fn)
{
    const RawArray* slots = k_slots.array(inv);
    if (!slots || !slots->data || slots->num <= 0 || slots->num > 10000)
    {
        return;
    }
    for (std::int32_t i = 0; i < slots->num; ++i)
    {
        const std::uint8_t* slot = k_slots.entry(*slots, i);
        const auto quantity = *reinterpret_cast<const std::int32_t*>(slot + k_slot_quantity);
        const std::string& path = slot_path(*reinterpret_cast<const RawSoftPtr*>(slot));
        if (quantity > 0 && !path.empty() && path != "None")
        {
            fn(path, quantity);
        }
    }
}

// Every slot's item name and quantity as they sit in memory.
void raw_slots(UObject* inv, std::vector<std::pair<std::uint64_t, std::int32_t>>& out)
{
    out.clear();
    const RawArray* slots = k_slots.array(inv);
    if (!slots || !slots->data || slots->num <= 0 || slots->num > 10000)
    {
        return;
    }
    for (std::int32_t i = 0; i < slots->num; ++i)
    {
        const std::uint8_t* slot = k_slots.entry(*slots, i);
        std::uint64_t name = 0;
        std::memcpy(&name, reinterpret_cast<const RawSoftPtr*>(slot)->asset_path, sizeof(name));
        out.emplace_back(name, *reinterpret_cast<const std::int32_t*>(slot + k_slot_quantity));
    }
}

std::int32_t amount_in(UObject* inv, const std::string& item)
{
    std::int32_t total = 0;
    each_slot(inv, [&](const std::string& path, std::int32_t quantity) {
        if (path == item)
        {
            total += quantity;
        }
    });
    return total;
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
        [this](SyncContext& ctx, core::PlayerId, const core::WarehouseStockMsg& m) { on_stock(ctx, m); });
}

void WarehouseShare::start(SyncContext& ctx)
{
    m_role = ctx.role;
    m_running = check_layout("warehouse", k_layout);
    m_poll.reset();
    m_stock.reset();
    m_expected.clear();
    m_owed.clear();
    m_seen_valid = false;
}

void WarehouseShare::stop()
{
    m_running = false;
    m_stock.reset();
    m_expected.clear();
    m_owed.clear();
    m_seen_valid = false;
}

std::string WarehouseShare::dump() const
{
    return m_stock.waiting() ? std::string("warehouse counts from the host never applied") : "";
}

void WarehouseShare::dump_state(std::vector<std::string>& out, double) const
{
    out.push_back(std::format("warehouse: inventory {}, {} delta(s) owed an answer, expected pallet gains: {}",
                              m_inventory.cached() ? "found" : "not found", m_owed.size(),
                              core::counts_text(m_expected.left())));
    for (auto& line : m_stock.describe("warehouse"))
    {
        out.push_back(std::move(line));
    }
}

UObject* WarehouseShare::inventory(double now)
{
    const bool known = m_inventory.cached() != nullptr;
    UObject* inv = m_inventory.get(now, find_warehouse_inventory);
    if (!inv || known)
    {
        return inv;
    }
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
    find_all_of(STR("MagazineShelf_C"), racks);
    for (UObject* rack : racks)
    {
        if (!rack || rack->HasAnyFlags(RF_ClassDefaultObject))
        {
            continue;
        }
        if (UObject* inv = k_rack_inventory.object(rack))
        {
            return inv;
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
    each_slot(inv, [&](const std::string& path, std::int32_t quantity) { counts[path] += quantity; });
    return counts;
}

std::optional<std::int32_t> WarehouseShare::set_amount(UObject* inv, const std::string& item, std::int32_t target)
{
    const std::int32_t have = amount_in(inv, item);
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
    return amount_in(inv, item);
}

// Most polls find the slots exactly as the last one compared them with the known counts; then there is
// nothing to report and no count map to build. Whatever else changes the known counts clears m_seen_valid.
bool WarehouseShare::same_slots(UObject* inv)
{
    raw_slots(inv, m_slots);
    if (m_seen_valid && m_seen_inventory == inv && m_slots == m_seen)
    {
        return true;
    }
    m_seen.swap(m_slots);
    m_seen_inventory = inv;
    m_seen_valid = true;
    return false;
}

void WarehouseShare::tick(SyncContext& ctx)
{
    const double now = ctx.now;
    if (!m_running || (m_poll.waiting(now) && !m_stock.has_fresh()))
    {
        return;
    }
    m_poll.wait(now);
    const auto due = m_stock.take_due(true);
    UObject* inv = inventory(now);
    if (!inv)
    {
        return;
    }
    if (!due.empty())
    {
        // kept and retried if an item couldn't be set, like shelves
        const auto set = [&](const std::string& item, std::int32_t target) {
            const auto actual = set_amount(inv, item, target);
            if (actual)
            {
                trace(k_cat, k_system, "warehouse {}: applied the host's {}, now {}", core::short_path(item), target,
                      *actual);
            }
            else
            {
                trace(k_cat, k_system, "warehouse {}: could not apply the host's {}", core::short_path(item), target);
            }
            return actual;
        };
        auto result = m_stock.apply(k_store, read(inv), set, now);
        m_seen_valid = false;
        if (!result.done)
        {
            trace(k_cat, k_system, "some of the host's warehouse counts could not be set; retrying");
        }
        if (result.held > 0)
        {
            trace(k_cat, k_system, "{} of the host's warehouse counts wait for its answer to a change made here",
                  result.held);
        }
        send_deltas(ctx, std::move(result.local));
    }
    answer_owed(ctx, inv);
    if (same_slots(inv))
    {
        return;
    }
    auto changes = m_stock.observe(k_store, read(inv));
    if (m_role != core::Role::Host)
    {
        send_deltas(ctx, std::move(changes));
        return;
    }
    for (const auto& change : changes)
    {
        trace(k_cat, k_system, "warehouse {} changed here by {:+}; sent {}", core::short_path(change.item),
              change.delta, change.amount);
        ctx.out.broadcast(core::WarehouseStockMsg{change.item, change.amount, core::k_no_player, 0});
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
        const std::uint32_t seq = m_stock.sent(k_store, change.item, ctx.now);
        trace(k_cat, k_system, "warehouse {} changed here by {:+} to {}; sent to the host as change {}",
              core::short_path(change.item), change.delta, change.amount, seq);
        ctx.out.to_host(core::WarehouseDeltaMsg{change.item, change.delta, seq});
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
    if (log_on(k_cat))
    {
        trace(k_cat, k_system, "sent the warehouse to player {}: {}", id, core::counts_text(to_counts(msg.items)));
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
        trace(k_cat, k_system, "player {} changed warehouse {} by {:+}; the warehouse isn't found yet, answered later",
              from, core::short_path(d.item), d.delta);
        m_owed[{from, d.item}] = d.seq;
        return;
    }
    const std::int32_t target = core::StockReplica::target(amount_in(inv, d.item), d.delta);
    if (const auto actual = set_amount(inv, d.item, target))
    {
        trace(k_cat, k_system, "player {} changed warehouse {} by {:+} (change {}); applied, now {}", from,
              core::short_path(d.item), d.delta, d.seq, *actual);
        m_stock.set_known(k_store, d.item, *actual);
        m_seen_valid = false;
        ctx.out.broadcast(core::WarehouseStockMsg{d.item, *actual, from, d.seq});
    }
    else
    {
        trace(k_cat, k_system, "player {} changed warehouse {} by {:+}; could not apply it, so it gets the count back",
              from, core::short_path(d.item), d.delta);
        ctx.out.to_player(from, core::WarehouseStockMsg{d.item, amount_in(inv, d.item), from, d.seq});
    }
}

void WarehouseShare::answer_owed(SyncContext& ctx, UObject* inv)
{
    if (m_owed.empty())
    {
        return;
    }
    const auto counts = read(inv);
    for (const auto& [key, seq] : std::exchange(m_owed, {}))
    {
        const auto& [player, item] = key;
        ctx.out.to_player(player, core::WarehouseStockMsg{item, amount_of(counts, item), player, seq});
    }
}

void WarehouseShare::on_contents(const core::WarehouseContentsMsg& contents)
{
    if (m_running)
    {
        if (log_on(k_cat))
        {
            trace(k_cat, k_system, "host sent the warehouse: {}", core::counts_text(to_counts(contents.items)));
        }
        m_stock.set_contents(k_store, to_counts(contents.items));
    }
}

void WarehouseShare::on_stock(SyncContext& ctx, const core::WarehouseStockMsg& stock)
{
    if (m_running)
    {
        const std::uint32_t answers = core::answered_here(ctx.session.local_id(), stock.by, stock.seq);
        trace(k_cat, k_system, "host set warehouse {} to {} (answers change {})", core::short_path(stock.item),
              stock.amount, answers);
        m_stock.set_stock(k_store, stock.item, stock.amount, answers);
    }
}

} // namespace gsscoop::game
