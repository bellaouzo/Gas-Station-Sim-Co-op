#include "ShelfShare.h"

#include "core/DumpText.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "shelves";
constexpr auto k_cat = core::LogCat::Shelves;
constexpr std::int64_t k_max_count = std::numeric_limits<std::int32_t>::max();
constexpr std::int32_t k_unread = std::numeric_limits<std::int32_t>::min(); // GetItemAmount could not be called

// AShelf.Products is TArray<FProductsStruct>; each entry starts with the product's UClass*.
const ArrayLayout k_products{L"Products", 0x10, {{L"ItemClass", 0x0, 8}}};
const LayoutTable k_layout{"shelf sharing", {{L"/Script/GSS2.Shelf", {&k_products}}}};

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
    router.on<core::ShelfStockMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::ShelfStockMsg& m) { on_stock(ctx, m); });
}

void ShelfShare::start(SyncContext& ctx)
{
    m_role = ctx.role;
    m_running = check_layout("shelves", k_layout);
    m_poll.reset();
    m_sweep.reset();
    m_stock.reset();
    m_paths.clear();
    m_reads.clear();
    m_unknown_logged.clear();
}

void ShelfShare::stop()
{
    m_running = false;
    m_sweep.reset();
    m_stock.reset();
    m_paths.clear();
    m_reads.clear();
    m_unknown_logged.clear();
}

std::string ShelfShare::dump() const
{
    return m_stock.waiting() ? std::format("{} shelf update(s) from the host never applied", m_stock.waiting()) : "";
}

void ShelfShare::dump_state(std::vector<std::string>& out, double) const
{
    out.push_back(std::format("shelves: {} with known counts, {} waiting for the host's counts",
                              m_stock.known_all().size(), m_stock.waiting()));
    for (auto& line : m_stock.describe("shelf"))
    {
        out.push_back(std::move(line));
    }
}

std::vector<core::NetId> ShelfShare::shelf_ids(EntityRegistry& entities)
{
    if (!m_shelf_class)
    {
        m_shelf_class = find_object_as<UClass>(STR("/Script/GSS2.Shelf"));
    }
    if (!m_shelf_class)
    {
        return {};
    }
    return entities.ids_where("shelves", [this](UObject* obj) { return obj->IsA(m_shelf_class); });
}

std::vector<std::pair<core::NetId, UObject*>> ShelfShare::shelves(EntityRegistry& entities)
{
    std::vector<std::pair<core::NetId, UObject*>> out;
    for (const core::NetId id : shelf_ids(entities))
    {
        if (UObject* obj = entities.actor(id))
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
    auto* cls = find_object_as<UClass>(widen(path));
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

// Items that just sold out may already be gone from Products, so they are asked for too.
std::vector<FWeakObjectPtr> ShelfShare::known_classes(core::NetId id)
{
    std::vector<FWeakObjectPtr> out;
    if (const core::StockCounts* known = m_stock.known_counts(id))
    {
        for (const auto& [item, amount] : *known)
        {
            if (UClass* cls = item_class(item))
            {
                out.emplace_back(cls);
            }
        }
    }
    return out;
}

ShelfShare::Reading ShelfShare::reading(UObject* shelf, const std::vector<FWeakObjectPtr>& known)
{
    Reading out;
    const auto add = [&out](UClass* cls) {
        if (cls && std::find(out.classes.begin(), out.classes.end(), cls) == out.classes.end())
        {
            out.classes.push_back(cls);
        }
    };
    if (const RawArray* products = k_products.array(shelf);
        products && products->data && products->num > 0 && products->num < 1000)
    {
        for (std::int32_t i = 0; i < products->num; ++i)
        {
            add(*reinterpret_cast<UClass**>(k_products.entry(*products, i)));
        }
    }
    for (const FWeakObjectPtr& cls : known)
    {
        add(static_cast<UClass*>(cls.Get()));
    }
    FunctionCall call(shelf, STR("GetItemAmount"));
    out.amounts.reserve(out.classes.size());
    for (UClass* cls : out.classes)
    {
        const bool ok = call.set<UClass*>("ItemToCheck", cls) && call.invoke();
        out.amounts.push_back(ok ? call.get<std::int32_t>("ReturnValue").value_or(k_unread) : k_unread);
    }
    return out;
}

core::StockCounts ShelfShare::counts_of(const Reading& reading)
{
    core::StockCounts counts;
    for (std::size_t i = 0; i < reading.classes.size(); ++i)
    {
        if (reading.amounts[i] != k_unread)
        {
            counts[path_of(reading.classes[i])] = reading.amounts[i];
        }
    }
    return counts;
}

core::StockCounts ShelfShare::read(core::NetId id, UObject* shelf)
{
    return counts_of(reading(shelf, known_classes(id)));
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
    const bool poll = m_poll.due(now);
    std::set<core::NetId> applied;
    if (m_role == core::Role::Client && (poll || m_stock.has_fresh()))
    {
        applied = apply_pending(ctx, entities, poll);
    }
    sweep_shelves(ctx, applied);
}

// A shelf that was stored or whose level unloaded leaves the entity table on every machine. Its counts go
// with it, or the desync check would compare them against machines that never had the shelf.
void ShelfShare::forget_removed(SyncContext& ctx)
{
    const core::EntityTable& table = ctx.entities.table();
    for (const core::NetId id : m_stock.drop_unlisted([&](core::NetId shelf) { return table.desc(shelf) != nullptr; }))
    {
        m_reads.erase(id);
        trace(k_cat, k_system, "shelf {} is gone; forgot its counts", id);
    }
}

void ShelfShare::poll_shelves(SyncContext& ctx)
{
    forget_removed(ctx);
    for (const auto& [id, shelf] : shelves(ctx.entities))
    {
        poll_shelf(ctx, id, shelf);
    }
}

void ShelfShare::sweep_shelves(SyncContext& ctx, const std::set<core::NetId>& skip)
{
    if (m_sweep.due(ctx.now))
    {
        forget_removed(ctx);
        m_sweep.begin(shelf_ids(ctx.entities), ctx.now);
    }
    for (const core::NetId id : m_sweep.take(ctx.now))
    {
        // apply() has just read it and reported what changed
        if (UObject* shelf = skip.contains(id) ? nullptr : ctx.entities.actor(id))
        {
            poll_shelf(ctx, id, shelf);
        }
    }
}

void ShelfShare::poll_shelf(SyncContext& ctx, core::NetId id, UObject* shelf)
{
    const bool first = !m_stock.has_baseline(id);
    // Most readings find the shelf as the last one left it. Those are told apart by product class and
    // amount alone, before any path or count map is built. Whatever else changes the known counts drops
    // the shelf from m_reads.
    ShelfRead& seen = m_reads[id];
    const bool kept = !first && seen.shelf.Get() == shelf;
    if (!kept)
    {
        seen = ShelfRead{FWeakObjectPtr(shelf), known_classes(id), {}};
    }
    Reading now = reading(shelf, seen.known);
    if (kept && now == seen.last)
    {
        return;
    }
    const core::StockCounts counts = counts_of(now);
    // A shelf that streamed in mid-session: players already here never got its contents.
    if (first && m_role == core::Role::Host)
    {
        if (log_on(k_cat))
        {
            trace(k_cat, k_system, "sent shelf {} as it streamed in: {}", id, core::counts_text(counts));
        }
        ctx.out.broadcast(contents_msg(id, counts));
    }
    for (const auto& change : m_stock.observe(id, counts))
    {
        if (m_role == core::Role::Host)
        {
            trace(k_cat, k_system, "shelf {} {} changed here by {:+}; sent {}", id, core::short_path(change.item),
                  change.delta, change.amount);
            ctx.out.broadcast(core::ShelfStockMsg{id, change.item, change.amount, core::k_no_player, 0});
        }
        else
        {
            const std::uint32_t seq = m_stock.sent(id, change.item, ctx.now);
            trace(k_cat, k_system, "shelf {} {} changed here by {:+} to {}; sent to the host as change {}", id,
                  core::short_path(change.item), change.delta, change.amount, seq);
            ctx.out.to_host(core::ShelfDeltaMsg{id, change.item, change.delta, seq});
        }
    }
    seen.last = std::move(now);
    seen.known = known_classes(id);
}

void ShelfShare::before_replay(SyncContext& ctx)
{
    if (m_running && m_role == core::Role::Client)
    {
        poll_shelves(ctx);
    }
}

void ShelfShare::after_replay(SyncContext& ctx)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    int changed = 0;
    m_reads.clear();
    for (const auto& [id, shelf] : shelves(ctx.entities))
    {
        if (m_stock.has_baseline(id))
        {
            changed += static_cast<int>(m_stock.observe(id, read(id, shelf)).size());
        }
    }
    if (changed > 0)
    {
        log_info(k_system,
                 std::format("kept {} shelf changes a quest catch-up made here; the host refills its own", changed));
    }
}

void ShelfShare::on_join(SyncContext& ctx, core::PlayerId player)
{
    if (!m_running)
    {
        return;
    }
    const auto all = shelves(ctx.entities);
    for (const auto& [id, shelf] : all)
    {
        ctx.out.to_player(player, contents_msg(id, read(id, shelf)));
    }
    trace(k_cat, k_system, "sent the contents of {} shelves to player {}", all.size(), player);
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
        actual = set_amount(shelf, d.item, core::StockReplica::target(*current, d.delta));
    }
    if (!actual)
    {
        trace(k_cat, k_system,
              "player {} changed shelf {} {} by {:+} (change {}); could not apply it, so it gets the count back", from,
              d.shelf, core::short_path(d.item), d.delta, d.seq);
        correct(ctx, d, from, shelf);
        return;
    }
    trace(k_cat, k_system, "player {} changed shelf {} {} by {:+} (change {}); applied, now {}", from, d.shelf,
          core::short_path(d.item), d.delta, d.seq, *actual);
    m_stock.set_known(d.shelf, d.item, *actual);
    m_reads.erase(d.shelf);
    ctx.out.broadcast(core::ShelfStockMsg{d.shelf, d.item, *actual, from, d.seq});
}

// The sender already changed its own shelf, so it gets the host's count back even when nothing changed here.
void ShelfShare::correct(SyncContext& ctx, const core::ShelfDeltaMsg& d, core::PlayerId to, UObject* shelf)
{
    if (m_stock.has_baseline(d.shelf))
    {
        ctx.out.to_player(to, core::ShelfStockMsg{d.shelf, d.item, m_stock.known(d.shelf, d.item), to, d.seq});
    }
    else
    {
        ctx.out.to_player(to, contents_msg(d.shelf, read(d.shelf, shelf)));
    }
}

void ShelfShare::on_contents(const core::ShelfContentsMsg& contents)
{
    if (m_running)
    {
        if (log_on(k_cat))
        {
            trace(k_cat, k_system, "host sent shelf {}: {}", contents.shelf,
                  core::counts_text(to_counts(contents.items)));
        }
        m_stock.set_contents(contents.shelf, to_counts(contents.items));
    }
}

void ShelfShare::on_stock(SyncContext& ctx, const core::ShelfStockMsg& stock)
{
    if (m_running)
    {
        const std::uint32_t answers = core::answered_here(ctx.session.local_id(), stock.by, stock.seq);
        trace(k_cat, k_system, "host set shelf {} {} to {} (answers change {})", stock.shelf,
              core::short_path(stock.item), stock.amount, answers);
        m_stock.set_stock(stock.shelf, stock.item, stock.amount, answers);
    }
}

// Host updates apply on the next tick. Ones still waiting for a shelf or a product class retry on the poll.
std::set<core::NetId> ShelfShare::apply_pending(SyncContext& ctx, EntityRegistry& entities, bool all)
{
    std::set<core::NetId> applied;
    for (const core::NetId id : m_stock.take_due(all))
    {
        UObject* shelf = entities.actor(id);
        if (!shelf)
        {
            continue;
        }
        applied.insert(id);
        const auto set = [&](const std::string& item, std::int32_t target) {
            const auto actual = set_amount(shelf, item, target);
            if (actual)
            {
                trace(k_cat, k_system, "shelf {} {}: applied the host's {}, now {}", id, core::short_path(item), target,
                      *actual);
            }
            else
            {
                trace(k_cat, k_system, "shelf {} {}: could not apply the host's {}", id, core::short_path(item),
                      target);
            }
            return actual;
        };
        const auto result = m_stock.apply(id, read(id, shelf), set, ctx.now);
        m_reads.erase(id);
        for (const auto& change : result.local)
        {
            const std::uint32_t seq = m_stock.sent(id, change.item, ctx.now);
            trace(k_cat, k_system,
                  "shelf {} {} changed here by {:+} before the host's counts; sent to the host as change {}", id,
                  core::short_path(change.item), change.delta, seq);
            ctx.out.to_host(core::ShelfDeltaMsg{id, change.item, change.delta, seq});
        }
        if (result.held > 0)
        {
            trace(k_cat, k_system, "shelf {}: {} of the host's counts wait for its answer to a change made here", id,
                  result.held);
        }
        if (!result.done)
        {
            trace(k_cat, k_system, "shelf {}: some of the host's counts could not be set; retrying", id);
        }
    }
    return applied;
}

} // namespace gsscoop::game
