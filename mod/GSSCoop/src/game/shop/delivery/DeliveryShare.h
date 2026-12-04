#pragma once
// The host's products truck for everyone (docs/systems/orders.md): clients see its crate, doors and
// parking, any player opens the doors, and the host decides who takes the pallet. The goods leave the
// host's truck once, on the grant, and reach the shared warehouse when the carrier drops them. Orders
// placed on a client go through OrderForward. Game thread only.
#include "core/session/Actions.h"
#include "core/sync/DeliverySync.h"
#include "core/sync/EntityTable.h"
#include "game/SyncSystem.h"
#include "OrderForward.h"
#include "OrderProbe.h"

#include <array>
#include <map>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class CustomerShare;
class HookCall;
class PlayerActions;
struct TruckParts;

class DeliveryShare final : public SyncSystem
{
  public:
    DeliveryShare(PlayerActions& actions, CustomerShare& customers) : m_actions(actions), m_customers(customers) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    // A client empties its replica trucks first: a truck destroyed with goods gives them back to the
    // pending order.
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    struct Applied
    {
        RC::Unreal::FWeakObjectPtr actor;
        bool seen{};
        bool parked{};
        std::array<bool, 2> doors{};
        core::StockCounts cargo;
    };
    struct Ask
    {
        core::NetId truck{core::k_no_entity};
        RC::Unreal::FWeakObjectPtr pawn;
        RC::Unreal::FWeakObjectPtr component;
        bool sent{};
    };
    struct Carry
    {
        core::NetId truck{core::k_no_entity};
        RC::Unreal::FWeakObjectPtr pallet;
        double done_at{};
    };

    // host
    void poll_trucks(SyncContext& ctx);
    core::ActionReply on_take(core::PlayerId from, core::NetId truck);
    void on_door(const core::TruckDoorMsg& msg);
    void on_pallet_done(core::PlayerId from, const core::PalletDoneMsg& msg);
    void give_back(core::NetId truck, const core::StockCounts& cargo, bool to_truck);
    // client
    bool client_active() const;
    void on_state(const core::DeliveryTruckMsg& msg);
    void apply_trucks();
    void apply_truck(core::NetId id, const core::TruckState& state, Applied& a, const TruckParts& parts);
    core::NetId replica_of(RC::Unreal::UObject* part, int* door) const;
    bool on_crate_click(HookCall& call);
    void on_door_click(RC::Unreal::UObject* door);
    void ask(SyncContext& ctx);
    void on_answer(const core::ActionOutcome& outcome);
    void watch_pallet(double now);

    PlayerActions& m_actions;
    CustomerShare& m_customers;
    core::DeliveryHost m_host;
    core::DeliveryClient m_client;
    OrderForward m_orders;
    OrderProbe m_probe;
    std::map<core::NetId, RC::Unreal::FWeakObjectPtr> m_trucks; // host: live products trucks
    std::map<core::EntityHandle, bool> m_parked;                // host: VehicleInteractMode, per truck
    std::map<core::NetId, Applied> m_applied;                   // client: what each replica shows
    std::optional<Ask> m_ask;                                   // client: a crate click waiting for the host
    std::optional<Carry> m_carry;                               // client: the pallet this player carries
    std::vector<core::Message> m_outgoing;                      // client: sent to the host next tick
    bool m_passing{};                                           // the crate interaction this mod runs itself
    bool m_show{};
    double m_now{};
    double m_next_poll{};
};

} // namespace gsscoop::game
