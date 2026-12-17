#pragma once
#include "core/Every.h"
#include "core/protocol/StockMessages.h"
#include "core/Sweep.h"
#include "core/sync/StockReplica.h"
#include "game/SyncSystem.h"

#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UClass;
} // namespace RC::Unreal

namespace gsscoop::game
{

class ArrayLayout;
class EntityRegistry;
struct LayoutTable;

// Shelf contents owned by the host (docs/systems/shop.md). Customers still run on every machine, so
// clients report every change on their shelves as a delta; the host applies it and broadcasts the count.
class ShelfShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    // A catch-up refilling shelves (Q29) is the host's to share; those changes aren't sent.
    void before_replay(SyncContext& ctx) override;
    void after_replay(SyncContext& ctx) override;
    std::string dump() const override;
    void dump_state(std::vector<std::string>& out, double now) const override;

    const core::StockReplica& stock() const { return m_stock; }

  private:
    void on_delta(SyncContext& ctx, core::PlayerId from, const core::ShelfDeltaMsg& d); // host
    void on_contents(const core::ShelfContentsMsg& contents);                           // client
    void on_stock(SyncContext& ctx, const core::ShelfStockMsg& stock);                  // client
    struct ClassPath
    {
        RC::Unreal::FWeakObjectPtr cls;
        std::string path;
    };
    // One pass over a shelf: its product classes and GetItemAmount of each.
    struct Reading
    {
        std::vector<RC::Unreal::UClass*> classes;
        std::vector<std::int32_t> amounts;
        bool operator==(const Reading&) const = default;
    };
    struct ShelfRead
    {
        RC::Unreal::FWeakObjectPtr shelf;
        std::vector<RC::Unreal::FWeakObjectPtr> known; // the classes of the counts the shelf is known by
        Reading last;                                  // what those counts were last compared with
    };

    std::vector<core::NetId> shelf_ids(EntityRegistry& entities);
    std::vector<std::pair<core::NetId, RC::Unreal::UObject*>> shelves(EntityRegistry& entities);
    core::StockCounts read(core::NetId id, RC::Unreal::UObject* shelf);
    Reading reading(RC::Unreal::UObject* shelf, const std::vector<RC::Unreal::FWeakObjectPtr>& known);
    std::vector<RC::Unreal::FWeakObjectPtr> known_classes(core::NetId id);
    core::StockCounts counts_of(const Reading& reading);
    const std::string& path_of(RC::Unreal::UClass* cls);
    std::optional<std::int32_t> amount(RC::Unreal::UObject* shelf, RC::Unreal::UClass* item);
    std::optional<std::int32_t> set_amount(RC::Unreal::UObject* shelf, const std::string& item, std::int32_t target);
    RC::Unreal::UClass* item_class(const std::string& path);
    void correct(SyncContext& ctx, const core::ShelfDeltaMsg& d, core::PlayerId to, RC::Unreal::UObject* shelf);
    void poll_shelves(SyncContext& ctx);
    void sweep_shelves(SyncContext& ctx, const std::set<core::NetId>& skip);
    void poll_shelf(SyncContext& ctx, core::NetId id, RC::Unreal::UObject* shelf);
    void forget_removed(SyncContext& ctx);
    // returns the shelves it read, so the poll in the same tick can skip them
    std::set<core::NetId> apply_pending(SyncContext& ctx, EntityRegistry& entities, bool all);

    // AShelf.Products, and the table start() checks before anything is read through it.
    static const ArrayLayout k_products;
    static const LayoutTable k_layout;

    // Host counts wait in it for the client's shelf to resolve, or for a product class to load.
    core::StockReplica m_stock;
    core::Every m_poll{0.5}; // retries host counts that wait
    // Every shelf is read twice a second, a few in each frame: a read is a GetItemAmount call per product.
    core::Sweep m_sweep{0.5, 0.4};
    RC::Unreal::UClass* m_shelf_class{};
    std::unordered_map<std::string, RC::Unreal::FWeakObjectPtr> m_classes;
    std::unordered_map<RC::Unreal::UClass*, ClassPath> m_paths;
    std::unordered_map<core::NetId, ShelfRead> m_reads; // shelves whose last reading still matches the counts
    std::set<std::string> m_missing_logged;
    std::set<std::string> m_failed_logged;
    std::set<core::NetId> m_unknown_logged;
};

} // namespace gsscoop::game
