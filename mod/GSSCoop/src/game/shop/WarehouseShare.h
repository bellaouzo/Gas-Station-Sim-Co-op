#pragma once
#include "game/SyncSystem.h"
#include "core/sync/StockSync.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// One warehouse for the session, owned by the host (docs/systems/shop.md, orders.md). Deliveries,
// restocking from the warehouse and anything else that changes it are polled, like shelves: clients send
// changes as deltas, the host applies them and broadcasts the counts.
class WarehouseShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override;  // host

  private:
    void on_delta(SyncContext& ctx, core::PlayerId from, const core::WarehouseDeltaMsg& d);  // host
    void on_contents(const core::WarehouseContentsMsg& contents);                            // client
    void on_stock(const core::WarehouseStockMsg& stock);                                     // client

    struct Pending
    {
        bool full{};
        core::StockCounts counts;
    };

    RC::Unreal::UObject* inventory(double now);
    core::StockCounts read(RC::Unreal::UObject* inventory);
    std::optional<std::int32_t> set_amount(RC::Unreal::UObject* inventory, const std::string& item,
                                           std::int32_t target);
    // false if some item could not be set; the caller keeps target and tries again
    bool apply(SyncContext& ctx, RC::Unreal::UObject* inventory, const Pending& target);
    void answer_owed(SyncContext& ctx, RC::Unreal::UObject* inventory);

    core::StockSync m_sync;
    double m_next_poll{};
    double m_next_search{};
    bool m_owner_logged{};
    RC::Unreal::FWeakObjectPtr m_inventory;
    std::optional<Pending> m_pending;
    std::set<std::string> m_failed_logged;
    // host: deltas that arrived while the warehouse couldn't be found; each sender gets the real count later
    std::set<std::pair<core::PlayerId, std::string>> m_owed;
};

// Item class path to quantity, summed over a UInventoryComponent's slots.
core::StockCounts inventory_counts(RC::Unreal::UObject* inventory);

} // namespace gsscoop::game
