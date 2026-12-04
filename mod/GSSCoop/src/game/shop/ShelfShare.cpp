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
#include <limits>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_poll_interval = 0.5;
constexpr std::int64_t k_max_count = std::numeric_limits<std::int32_t>::max();

// AShelf.Products is TArray<FProductsStruct>; each 0x10-byte entry starts with the product's UClass*.
constexpr std::size_t k_product_stride = 0x10;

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

void ShelfShare::routes(SyncRouter& router)
{
    router.on<core::ShelfDeltaMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::ShelfDeltaMsg& m) { on_delta(ctx, from, m); });
    router.on<core::ShelfContentsMsg>(
        [this](SyncContext&, core::PlayerId, const core::ShelfContentsMsg& m) { on_contents(m); });
    router.on<core::ShelfStockMsg>([this](SyncContext&, core::PlayerId, const core::ShelfStockMsg& m) { on_stock(m); });
}

void ShelfShare::start(SyncContext& ctx)
{
    m_role = ctx.role;
    m_running = true;
    m_next_poll = 0.0;
    m_sync.reset();
    m_pending.clear();
    m_fresh.clear();
    m_paths.clear();
    m_unknown_logged.clear();
}

void ShelfShare::stop()
{
    m_running = false;
    m_sync.reset();
    m_pending.clear();
    m_fresh.clear();
    m_paths.clear();
    m_unknown_logged.clear();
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

const std::string& ShelfShare::path_of(UClass* cls)
{
    auto [it, added] = m_paths.try_emplace(cls);
    // the address may belong to a newer class once the old one is collected
    if (added || it->second.cls.Get() != cls)
    {
        it->second = ClassPath{FWeakObjectPtr(cls), narrow(cls->GetPathName())};
    }
    return it->second.path;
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
    const std::int64_t diff = std::int64_t{target} - *current;
    if (diff != 0)
    {
        const auto step = static_cast<std::int32_t>(std::min<std::int64_t>(diff > 0 ? diff : -diff, k_max_count));
        FunctionCall call(shelf, diff > 0 ? STR("AddProduct") : STR("RemoveProduct"));
        const bool ok = call.set<UClass*>("ItemClass", cls) && call.set<std::int32_t>("Amount", step) && call.invoke();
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

void ShelfShare::tick(SyncContext& ctx)
{
    EntityRegistry& entities = ctx.entities;
    const double now = ctx.now;
    if (!m_running)
    {
        return;
    }
    const bool poll = now >= m_next_poll;
    std::set<core::NetId> applied;
    if (m_role == core::Role::Client && (poll || !m_fresh.empty()))
    {
        applied = apply_pending(ctx, entities, poll);
    }
    if (!poll)
    {
        return;
    }
    m_next_poll = now + k_poll_interval;
    for (const auto& [id, shelf] : shelves(entities))
    {
        // apply() has just read it and reported what changed
        if (applied.contains(id))
        {
            continue;
        }
        const bool first = !m_sync.has_baseline(id);
        const core::StockCounts counts = read(id, shelf);
        // A shelf that streamed in mid-session: players already here never got its contents.
        if (first && m_role == core::Role::Host)
        {
            ctx.out.broadcast(contents_msg(id, counts));
        }
        for (const auto& change : m_sync.observe(id, counts))
        {
            if (m_role == core::Role::Host)
            {
                ctx.out.broadcast(core::ShelfStockMsg{id, change.item, change.amount});
            }
            else
            {
                ctx.out.to_host(core::ShelfDeltaMsg{id, change.item, change.delta});
            }
        }
    }
}

void ShelfShare::on_join(SyncContext& ctx, core::PlayerId player)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& [id, shelf] : shelves(ctx.entities))
    {
        ctx.out.to_player(player, contents_msg(id, read(id, shelf)));
    }
}

void ShelfShare::on_delta(SyncContext& ctx, core::PlayerId from, const core::ShelfDeltaMsg& d)
{
    if (!m_running)
    {
        return;
    }
    UObject* shelf = ctx.entities.actor(d.shelf);
    if (!shelf)
    {
        if (m_unknown_logged.insert(d.shelf).second)
        {
            log_warn("shelves", std::format("a player changed shelf {}, which isn't loaded here; ignored", d.shelf));
        }
        return;
    }
    UClass* cls = item_class(d.item);
    std::optional<std::int32_t> actual;
    if (const auto current = cls ? amount(shelf, cls) : std::nullopt)
    {
        // Clamped by the shelf itself too: AddProduct stops at capacity, RemoveProduct at zero. The real
        // count goes back out either way, which corrects the client.
        const auto target = std::clamp<std::int64_t>(std::int64_t{*current} + d.delta, 0, k_max_count);
        actual = set_amount(shelf, d.item, static_cast<std::int32_t>(target));
    }
    if (!actual)
    {
        correct(ctx, from, d.shelf, shelf, d.item);
        return;
    }
    m_sync.set_known(d.shelf, d.item, *actual);
    ctx.out.broadcast(core::ShelfStockMsg{d.shelf, d.item, *actual});
}

// The sender already changed its own shelf, so it gets the host's count back even when nothing changed here.
void ShelfShare::correct(SyncContext& ctx, core::PlayerId to, core::NetId id, UObject* shelf,
                         const std::string& item)
{
    if (m_sync.has_baseline(id))
    {
        ctx.out.to_player(to, core::ShelfStockMsg{id, item, m_sync.known(id, item)});
    }
    else
    {
        ctx.out.to_player(to, contents_msg(id, read(id, shelf)));
    }
}

void ShelfShare::on_contents(const core::ShelfContentsMsg& contents)
{
    if (m_running)
    {
        m_pending[contents.shelf] = Pending{true, to_counts(contents.items)};
        m_fresh.insert(contents.shelf);
    }
}

void ShelfShare::on_stock(const core::ShelfStockMsg& stock)
{
    if (m_running)
    {
        // merged into a pending ShelfContents if there is one, otherwise it only touches this item
        m_pending[stock.shelf].counts[stock.item] = stock.amount;
        m_fresh.insert(stock.shelf);
    }
}

// Host updates apply on the next tick. Ones still waiting for a shelf or a product class retry on the poll.
std::set<core::NetId> ShelfShare::apply_pending(SyncContext& ctx, EntityRegistry& entities, bool all)
{
    std::set<core::NetId> applied;
    for (auto it = m_pending.begin(); it != m_pending.end();)
    {
        UObject* shelf = all || m_fresh.contains(it->first) ? entities.actor(it->first) : nullptr;
        if (shelf)
        {
            applied.insert(it->first);
        }
        if (shelf && apply(ctx, it->first, shelf, it->second))
        {
            it = m_pending.erase(it);
        }
        else
        {
            ++it;
        }
    }
    m_fresh.clear();
    return applied;
}

bool ShelfShare::apply(SyncContext& ctx, core::NetId id, UObject* shelf, const Pending& target)
{
    // Report changes made here since the last poll before overwriting them, or they would be lost.
    for (const auto& change : m_sync.observe(id, read(id, shelf)))
    {
        ctx.out.to_host(core::ShelfDeltaMsg{id, change.item, change.delta});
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
