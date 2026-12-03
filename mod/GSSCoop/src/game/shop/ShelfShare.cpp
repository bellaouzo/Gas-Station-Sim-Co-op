#include "ShelfShare.h"

#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"

#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <algorithm>
#include <cstdint>
#include <format>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_poll_interval = 0.5;

// AShelf.Products is TArray<FProductsStruct>; each 0x10-byte entry starts with the product's UClass*.
constexpr std::size_t k_product_stride = 0x10;

std::string path_of(UClass* cls)
{
    return narrow(cls->GetPathName());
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

core::ShelfContentsMsg contents_msg(core::NetId id, const core::StockCounts& counts)
{
    core::ShelfContentsMsg msg{id, {}};
    for (const auto& [item, amount] : counts)
    {
        if (amount > 0)
        {
            msg.items.push_back(core::ShelfItem{item, amount});
        }
    }
    return msg;
}

} // namespace

void ShelfShare::start(core::Role role)
{
    m_role = role;
    m_running = true;
    m_next_poll = 0.0;
    m_sync.reset();
    m_pending.clear();
}

void ShelfShare::stop()
{
    m_running = false;
    m_sync.reset();
    m_pending.clear();
}

std::vector<std::pair<core::NetId, UObject*>> ShelfShare::shelves(EntityRegistry& entities)
{
    if (!m_shelf_class)
    {
        m_shelf_class = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/GSS2.Shelf"));
    }
    std::vector<std::pair<core::NetId, UObject*>> out;
    for (const core::NetId id : entities.ids())
    {
        if (UObject* obj = entities.actor(id); obj && m_shelf_class && obj->IsA(m_shelf_class))
        {
            out.emplace_back(id, obj);
        }
    }
    return out;
}

UClass* ShelfShare::item_class(const std::string& path)
{
    if (auto it = m_classes.find(path); it != m_classes.end())
    {
        if (UObject* cached = it->second.Get())
        {
            return static_cast<UClass*>(cached);
        }
    }
    auto* cls = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, widen(path));
    if (cls)
    {
        m_classes[path] = FWeakObjectPtr(cls);
    }
    else if (m_missing_logged.insert(path).second)
    {
        log_warn("shelves", std::format("product class '{}' isn't loaded here yet; its shelf update waits", path));
    }
    return cls;
}

std::optional<std::int32_t> ShelfShare::amount(UObject* shelf, UClass* item)
{
    FunctionCall call(shelf, STR("GetItemAmount"));
    if (!call.set<UClass*>("ItemToCheck", item) || !call.invoke())
    {
        return std::nullopt;
    }
    return call.get<std::int32_t>("ReturnValue");
}

core::StockCounts ShelfShare::read(core::NetId id, UObject* shelf)
{
    core::StockCounts counts;
    std::vector<UClass*> classes;
    if (const auto* products = shelf->GetValuePtrByPropertyNameInChain<RawArray>(STR("Products"));
        products && products->data && products->num > 0 && products->num < 1000)
    {
        for (std::int32_t i = 0; i < products->num; ++i)
        {
            auto* cls = *reinterpret_cast<UClass**>(products->data + i * k_product_stride);
            if (cls && std::find(classes.begin(), classes.end(), cls) == classes.end())
            {
                classes.push_back(cls);
            }
        }
    }
    // Items that just sold out may already be gone from Products; ask for them by name.
    for (const auto& known : m_sync.known_items(id))
    {
        if (UClass* cls = item_class(known); cls && std::find(classes.begin(), classes.end(), cls) == classes.end())
        {
            classes.push_back(cls);
        }
    }
    for (UClass* cls : classes)
    {
        if (const auto n = amount(shelf, cls))
        {
            counts[path_of(cls)] = *n;
        }
    }
    return counts;
}

std::optional<std::int32_t> ShelfShare::set_amount(UObject* shelf, const std::string& item, std::int32_t target)
{
    UClass* cls = item_class(item);
    if (!cls)
    {
        return std::nullopt;
    }
    const auto current = amount(shelf, cls);
    if (!current)
    {
        return std::nullopt;
    }
    const std::int32_t diff = target - *current;
    if (diff != 0)
    {
        FunctionCall call(shelf, diff > 0 ? STR("AddProduct") : STR("RemoveProduct"));
        const bool ok = call.set<UClass*>("ItemClass", cls) &&
                        call.set<std::int32_t>("Amount", diff > 0 ? diff : -diff) && call.invoke();
        if (!ok)
        {
            if (m_failed_logged.insert(item).second)
            {
                log_error("shelves", std::format("could not change {} on a shelf: AddProduct or RemoveProduct "
                                                "is missing or has other parameters",
                                                item));
            }
            return std::nullopt;
        }
    }
    return amount(shelf, cls);
}

void ShelfShare::tick(core::Session& session, EntityRegistry& entities, double now)
{
    if (!m_running || now < m_next_poll)
    {
        return;
    }
    m_next_poll = now + k_poll_interval;
    if (m_role == core::Role::Client)
    {
        apply_pending(session, entities);
    }
    for (const auto& [id, shelf] : shelves(entities))
    {
        const bool first = !m_sync.has_baseline(id);
        const core::StockCounts counts = read(id, shelf);
        // A shelf that streamed in mid-session: players already here never got its contents.
        if (first && m_role == core::Role::Host)
        {
            session.broadcast(contents_msg(id, counts));
        }
        for (const auto& change : m_sync.observe(id, counts))
        {
            if (m_role == core::Role::Host)
            {
                session.broadcast(core::ShelfStockMsg{id, change.item, change.amount});
            }
            else
            {
                session.send_to_host(core::ShelfDeltaMsg{id, change.item, change.delta});
            }
        }
    }
}

void ShelfShare::on_join(core::Session& session, EntityRegistry& entities, core::PlayerId player)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& [id, shelf] : shelves(entities))
    {
        session.send_to_player(player, contents_msg(id, read(id, shelf)));
    }
}

void ShelfShare::on_delta(core::Session& session, EntityRegistry& entities, const core::ShelfDeltaMsg& d)
{
    UObject* shelf = m_running ? entities.actor(d.shelf) : nullptr;
    UClass* cls = shelf ? item_class(d.item) : nullptr;
    const auto current = cls ? amount(shelf, cls) : std::nullopt;
    if (!current)
    {
        return;
    }
    // Clamped by the shelf itself: AddProduct stops at capacity, RemoveProduct at zero. The real count
    // goes back out either way, which corrects the client.
    const auto actual = set_amount(shelf, d.item, std::max(0, *current + d.delta));
    if (actual)
    {
        m_sync.set_known(d.shelf, d.item, *actual);
        session.broadcast(core::ShelfStockMsg{d.shelf, d.item, *actual});
    }
}

void ShelfShare::on_contents(const core::ShelfContentsMsg& contents)
{
    if (m_running)
    {
        m_pending[contents.shelf] = Pending{true, to_counts(contents.items)};
        m_next_poll = 0.0;
    }
}

void ShelfShare::on_stock(const core::ShelfStockMsg& stock)
{
    if (m_running)
    {
        // merged into a pending ShelfContents if there is one, otherwise it only touches this item
        m_pending[stock.shelf].counts[stock.item] = stock.amount;
        m_next_poll = 0.0;
    }
}

void ShelfShare::apply_pending(core::Session& session, EntityRegistry& entities)
{
    for (auto it = m_pending.begin(); it != m_pending.end();)
    {
        UObject* shelf = entities.actor(it->first);
        if (shelf && apply(session, it->first, shelf, it->second))
        {
            it = m_pending.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

bool ShelfShare::apply(core::Session& session, core::NetId id, UObject* shelf, const Pending& target)
{
    // Report changes made here since the last poll before overwriting them, or they would be lost.
    for (const auto& change : m_sync.observe(id, read(id, shelf)))
    {
        session.send_to_host(core::ShelfDeltaMsg{id, change.item, change.delta});
    }
    core::StockCounts wanted = target.counts;
    if (target.full)
    {
        for (const auto& item : m_sync.known_items(id))
        {
            wanted.try_emplace(item, 0);
        }
    }
    bool done = true;
    for (const auto& [item, amount] : wanted)
    {
        if (const auto actual = set_amount(shelf, item, amount))
        {
            m_sync.set_known(id, item, *actual);
        }
        else
        {
            done = false;
        }
    }
    return done;
}

} // namespace gsscoop::game
