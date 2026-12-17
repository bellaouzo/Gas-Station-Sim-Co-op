#pragma once
#include "core/Every.h"
#include "core/protocol/StockMessages.h"
#include "core/sync/StockReplica.h"
#include "game/engine/CachedObject.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>
#include <vector>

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
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;
    void dump_state(std::vector<std::string>& out, double now) const override;

    // client: gains the host counts itself (a dropped delivery pallet), kept out of the deltas sent
    void expect_gain(const core::StockCounts& counts) { m_expected.expect(counts); }
    // client: what of them never showed up; stops expecting it
    core::StockCounts end_expected() { return m_expected.take_left(); }
    bool expecting() const { return !m_expected.empty(); }

    const core::StockReplica& stock() const { return m_stock; }

  private:
    void on_delta(SyncContext& ctx, core::PlayerId from, const core::WarehouseDeltaMsg& d); // host
    void on_contents(const core::WarehouseContentsMsg& contents);                           // client
    void on_stock(SyncContext& ctx, const core::WarehouseStockMsg& stock);                  // client

    RC::Unreal::UObject* inventory(double now);
    core::StockCounts read(RC::Unreal::UObject* inventory);
    std::optional<std::int32_t> set_amount(RC::Unreal::UObject* inventory, const std::string& item,
                                           std::int32_t target);
    void answer_owed(SyncContext& ctx, RC::Unreal::UObject* inventory);
    bool same_slots(RC::Unreal::UObject* inventory);

    void send_deltas(SyncContext& ctx, std::vector<core::StockChange> changes); // client

    core::StockReplica m_stock;
    core::ExpectedGains m_expected;
    core::Every m_poll{0.5};
    bool m_owner_logged{};
    CachedObject m_inventory;
    std::set<std::string> m_failed_logged;
    // the slots' names and quantities the known counts were last compared with, and this poll's
    std::vector<std::pair<std::uint64_t, std::int32_t>> m_seen;
    std::vector<std::pair<std::uint64_t, std::int32_t>> m_slots;
    RC::Unreal::UObject* m_seen_inventory{}; // only compared, never read through
    bool m_seen_valid{};
    // host: deltas that arrived while the warehouse couldn't be found; each sender gets the real count later,
    // answering its newest one
    std::map<std::pair<core::PlayerId, std::string>, std::uint32_t> m_owed;
};

// The inventory the warehouse racks show, or null. Searches every rack; cache the result.
RC::Unreal::UObject* find_warehouse_inventory();

// Item class path to quantity, summed over a UInventoryComponent's slots.
core::StockCounts inventory_counts(RC::Unreal::UObject* inventory);

} // namespace gsscoop::game
