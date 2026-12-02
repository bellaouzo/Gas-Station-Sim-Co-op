#include "WarehouseShare.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <format>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_poll_interval = 0.5;
constexpr double k_search_interval = 2.0;
constexpr core::NetId k_store = 1;  // StockSync key; there is one warehouse

// UInventoryComponent.Slots is TArray<FSlotStruct> (0x78 bytes): ItemClass soft pointer at 0, QuantityItem at 0x28.
constexpr std::size_t k_slot_stride = 0x78;
constexpr std::size_t k_slot_quantity = 0x28;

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

void WarehouseShare::start(core::Role role)
{
    m_role = role;
    m_running = true;
    m_next_poll = 0.0;
    m_sync.reset();
    m_pending.reset();
}

void WarehouseShare::stop()
{
    m_running = false;
    m_sync.reset();
    m_pending.reset();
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
            m_inventory = FWeakObjectPtr(*inv);
            if (!std::exchange(m_owner_logged, true))
            {
                UObject* outer = (*inv)->GetOuterPrivate();
                log_info("warehouse", std::format("warehouse inventory is {} on {}", narrow((*inv)->GetName()),
                                                  outer ? narrow(outer->GetFullName()) : std::string("?")));
            }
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
    const auto current = read(inv);
    const auto it = current.find(item);
    const std::int32_t have = it == current.end() ? 0 : it->second;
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
    const auto after = read(inv);
    const auto found = after.find(item);
    return found == after.end() ? 0 : found->second;
}

void WarehouseShare::tick(core::Session& session, double now)
{
    if (!m_running || now < m_next_poll)
    {
        return;
    }
    m_next_poll = now + k_poll_interval;
    UObject* inv = inventory(now);
    if (!inv)
    {
        return;
    }
    if (m_pending && apply(session, inv, *m_pending))
    {
        m_pending.reset();  // otherwise kept and retried, like shelves
    }
    for (const auto& change : m_sync.observe(k_store, read(inv)))
    {
        if (m_role == core::Role::Host)
        {
            session.broadcast(core::WarehouseStockMsg{change.item, change.amount});
        }
        else
        {
            session.send_to_host(core::WarehouseDeltaMsg{change.item, change.delta});
        }
    }
}

void WarehouseShare::on_join(core::Session& session, core::PlayerId id, double now)
{
    UObject* inv = m_running ? inventory(now) : nullptr;
    if (!inv)
    {
        return;
    }
    core::WarehouseContentsMsg msg;
    for (const auto& [item, amount] : read(inv))
    {
        msg.items.push_back(core::ShelfItem{item, amount});
    }
    session.send_to_player(id, msg);
}

void WarehouseShare::on_delta(core::Session& session, const core::WarehouseDeltaMsg& d, double now)
{
    UObject* inv = m_running ? inventory(now) : nullptr;
    if (!inv)
    {
        return;
    }
    const auto current = read(inv);
    const auto it = current.find(d.item);
    const std::int32_t have = it == current.end() ? 0 : it->second;
    if (const auto actual = set_amount(inv, d.item, std::max(0, have + d.delta)))
    {
        m_sync.set_known(k_store, d.item, *actual);
        session.broadcast(core::WarehouseStockMsg{d.item, *actual});
    }
}

void WarehouseShare::on_contents(const core::WarehouseContentsMsg& contents)
{
    if (m_running)
    {
        m_pending = Pending{true, to_counts(contents.items)};
        m_next_poll = 0.0;
    }
}

void WarehouseShare::on_stock(const core::WarehouseStockMsg& stock)
{
    if (m_running)
    {
        if (!m_pending)
        {
            m_pending = Pending{};
        }
        m_pending->counts[stock.item] = stock.amount;
        m_next_poll = 0.0;
    }
}

bool WarehouseShare::apply(core::Session& session, UObject* inv, const Pending& target)
{
    // Report changes made here since the last poll before overwriting them, or they would be lost.
    for (const auto& change : m_sync.observe(k_store, read(inv)))
    {
        session.send_to_host(core::WarehouseDeltaMsg{change.item, change.delta});
    }
    core::StockCounts wanted = target.counts;
    if (target.full)
    {
        for (const auto& item : m_sync.known_items(k_store))
        {
            wanted.try_emplace(item, 0);
        }
    }
    bool done = true;
    for (const auto& [item, amount] : wanted)
    {
        if (const auto actual = set_amount(inv, item, amount))
        {
            m_sync.set_known(k_store, item, *actual);
        }
        else
        {
            done = false;
        }
    }
    return done;
}

} // namespace gsscoop::game
