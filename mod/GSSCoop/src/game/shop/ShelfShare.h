#pragma once
#include "core/session/Session.h"
#include "core/sync/StockSync.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UClass;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EntityRegistry;

// Shelf contents owned by the host (docs/systems/shop.md). Customers still run on every machine, so
// clients report every change on their shelves as a delta; the host applies it and broadcasts the count.
class ShelfShare
{
  public:
    void start(core::Role role);
    void stop();

    void tick(core::Session& session, EntityRegistry& entities, double now);
    void on_join(core::Session& session, EntityRegistry& entities, core::PlayerId id);              // host
    void on_delta(core::Session& session, EntityRegistry& entities, core::PlayerId from,
                  const core::ShelfDeltaMsg& d);                                                    // host
    void on_contents(const core::ShelfContentsMsg& contents);                                       // client
    void on_stock(const core::ShelfStockMsg& stock);                                                // client

  private:
    // Host counts waiting for the client's shelf to resolve, or for a product class to load.
    struct Pending
    {
        bool full{};  // a complete ShelfContents: anything not listed is removed
        core::StockCounts counts;
    };

    struct ClassPath
    {
        RC::Unreal::FWeakObjectPtr cls;
        std::string path;
    };

    std::vector<std::pair<core::NetId, RC::Unreal::UObject*>> shelves(EntityRegistry& entities);
    core::StockCounts read(core::NetId id, RC::Unreal::UObject* shelf);
    const std::string& path_of(RC::Unreal::UClass* cls);
    std::optional<std::int32_t> amount(RC::Unreal::UObject* shelf, RC::Unreal::UClass* item);
    std::optional<std::int32_t> set_amount(RC::Unreal::UObject* shelf, const std::string& item, std::int32_t target);
    RC::Unreal::UClass* item_class(const std::string& path);
    void correct(core::Session& session, core::PlayerId to, core::NetId id, RC::Unreal::UObject* shelf,
                 const std::string& item);
    // returns the shelves it read, so the poll in the same tick can skip them
    std::set<core::NetId> apply_pending(core::Session& session, EntityRegistry& entities, bool all);
    bool apply(core::Session& session, core::NetId id, RC::Unreal::UObject* shelf, const Pending& target);

    core::StockSync m_sync;
    core::Role m_role{core::Role::Host};
    bool m_running{};
    double m_next_poll{};
    RC::Unreal::UClass* m_shelf_class{};
    std::unordered_map<std::string, RC::Unreal::FWeakObjectPtr> m_classes;
    std::unordered_map<RC::Unreal::UClass*, ClassPath> m_paths;
    std::set<std::string> m_missing_logged;
    std::set<std::string> m_failed_logged;
    std::set<core::NetId> m_unknown_logged;
    std::map<core::NetId, Pending> m_pending;
    std::set<core::NetId> m_fresh;  // got a host update since the last tick
};

} // namespace gsscoop::game
