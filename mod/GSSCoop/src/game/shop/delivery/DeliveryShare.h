#pragma once
// The host's products truck for everyone (docs/systems/orders.md): clients see its crate, doors and
// parking, any player opens the doors, and the host decides who takes the pallet. The goods leave the
// host's truck once, on the grant, and the host puts them into the shared warehouse once, when the
// carrier's pallet is gone or the carrier leaves. Orders placed on a client go through OrderForward.
// Game thread only.
#include "core/Every.h"
#include "core/protocol/DeliveryMessages.h"
#include "core/protocol/MessageList.h"
#include "core/session/Actions.h"
#include "core/sync/DeliveryStatus.h"
#include "core/sync/DeliverySync.h"
#include "core/sync/EntityTable.h"
#include "DeliveryStatusShow.h"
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
class Notices;
class PlayerActions;
class WarehouseShare;
struct TruckParts;

class DeliveryShare final : public SyncSystem
{
  public:
    DeliveryShare(PlayerActions& actions, CustomerShare& customers, WarehouseShare& warehouse, Notices& notices)
        : m_actions(actions), m_customers(customers), m_warehouse(warehouse), m_notices(notices)
    {
    }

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
    std::string unsaved() const override;

    // Client: this game's ComingVehicles holds an entry for the host's vehicle of that core::k_coming_*
    // bit, so the PC shows it on its way.
    bool showing_coming(std::uint8_t bit) const { return m_running && m_show && m_status.showing(bit); }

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
    };

    // host
    void poll_trucks(SyncContext& ctx);
    void report_queue(SyncContext& ctx);
    bool parked(RC::Unreal::UObject* truck, core::NetId id);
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
    void end_expected();
    void on_coming(const core::DeliveryComingMsg& msg);
    void show_status();

    PlayerActions& m_actions;
    CustomerShare& m_customers;
    WarehouseShare& m_warehouse;
    Notices& m_notices;
    core::DeliveryHost m_host;
    core::DeliveryClient m_client;
    OrderForward m_orders;
    OrderProbe m_probe;
    std::map<core::NetId, RC::Unreal::FWeakObjectPtr> m_trucks; // host: live products trucks
    std::map<core::EntityHandle, bool> m_parked;                // host: VehicleInteractMode, per truck
    std::map<core::NetId, Applied> m_applied;                   // client: what each replica shows
    std::optional<Ask> m_ask;                                   // client: a crate click waiting for the host
    std::optional<Carry> m_carry;                               // client: the pallet this player carries
    double m_expect_until{};                                    // client: the dropped pallet's goods settle
    std::uint8_t m_queued{};                                    // host: last sent; client: last received
    core::ComingHold m_hold;                                    // client
    DeliveryStatusShow m_status;                                // client: the office PC's delivery status
    core::MessageList m_outgoing;                               // client: sent to the host next tick
    bool m_passing{};                                           // the crate interaction this mod runs itself
    bool m_show{};
    double m_now{};
    core::Every m_poll{0.25};
    bool m_poll_now{};
};

} // namespace gsscoop::game
