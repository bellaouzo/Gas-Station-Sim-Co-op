#pragma once
// Products ordered on a client. Its game pays from the shared wallet and leaves the goods pending, but no
// truck comes on a client, whose spawn tick is skipped. The client takes the goods out and sends them to
// the host, which puts them into its own pending order and queues its products truck, which takes them
// along. What is still pending after a while goes straight into the warehouse (docs/systems/orders.md).
// Game thread only.
#include "core/Every.h"
#include "core/protocol/DeliveryMessages.h"
#include "core/sync/DeliverySync.h"
#include "DeliveryQueue.h"
#include "game/mirror/MirrorTargets.h"
#include "game/SyncSystem.h"

#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class OrderForward
{
  public:
    void start(core::Role role);
    void stop();
    RC::Unreal::UObject* game_state(double now) { return m_singletons.find(L"GSSGameState", now); }

    // client, before PC_OrderList:TryOrderProducts runs; true refuses the order
    bool on_order(RC::Unreal::UObject* order_list, bool truck_on_road, double now);
    void tick(SyncContext& ctx);
    void on_forwarded(SyncContext& ctx, core::PlayerId from, const core::DeliveryOrderMsg& msg); // host
    std::string dump() const;

  private:
    void watch(SyncContext& ctx);       // client
    void deliver_due(SyncContext& ctx); // host
    void to_warehouse(core::PlayerId player, const core::StockCounts& items, RC::Unreal::UObject* pending);

    core::Role m_role{core::Role::Host};
    SingletonCache m_singletons;
    DeliveryQueue m_truck{"delivery", "/Game/Blueprints/Vehicles/ProductsTruck_BP.ProductsTruck_BP_C",
                          "products truck"}; // host
    core::HeldOrders m_held;                 // host
    core::StockCounts m_baseline;            // client: the pending order before this player's order
    double m_watch_until{};
    core::Every m_check{0.5};
    bool m_forwarded{};
    bool m_watching{};
};

} // namespace gsscoop::game
