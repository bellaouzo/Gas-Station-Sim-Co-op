#pragma once
// Every synced game system: hooks installed once, started and stopped with each session, ticked
// and fed the session's events. Game thread only.
#include "core/session/Actions.h"
#include "core/session/Session.h"
#include "game/building/BuildingShare.h"
#include "game/customers/ClientAuthority.h"
#include "game/customers/CustomerShare.h"
#include "game/customers/QueueNotifications.h"
#include "game/economy/ClockShare.h"
#include "game/economy/MoneyShare.h"
#include "game/engine/EntityRegistry.h"
#include "game/items/ItemShare.h"
#include "game/mirror/CallForward.h"
#include "game/mirror/FieldMirror.h"
#include "game/players/PuppetManager.h"
#include "game/shop/FuelPriceShare.h"
#include "game/shop/checkout/RemoteCheckout.h"
#include "game/shop/NozzleShare.h"
#include "game/shop/ShelfShare.h"
#include "game/shop/StationLocks.h"
#include "game/shop/WarehouseShare.h"
#include "platform/Config.h"

#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookRegistry;

class SyncSystems
{
  public:
    // config must outlive this; only its feature flags are read
    explicit SyncSystems(const platform::Config& config) : m_config(config) {}

    void install(HookRegistry& hooks, bool suppress_client_logic);
    // before the hooks go: the lock callbacks read the registry, and the world may already be gone
    void detach();

    // suppressed: this client skips its own customers and shows the host's instead
    void start(core::Role role, bool suppressed);
    void stop();
    void set_suppressing(bool active) { m_authority.set_active(active); }

    // every frame while a session runs
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now);
    void tick(core::Session& session, double now);
    // false if no sync system takes this event
    bool apply(core::Session& session, const core::SessionEvent& event, double now);

    // session is null without one; done then gets TimedOut
    void request_action(core::Session* session, core::ActionId action, core::NetId entity, core::Bytes args,
                        core::ActionDone done, double now);

    EntityRegistry& entities() { return m_entities; }
    core::ActionHost& action_host() { return m_action_host; }
    std::vector<NameTag> name_tags() const { return m_puppets.name_tags(); }

  private:
    void install_building(HookRegistry& hooks);

    template <class Event> bool on(core::Session&, const Event&, double)
    {
        return false;
    }
    bool on(core::Session& session, const core::ev::RemoteJoined& e, double now);
    bool on(core::Session& session, const core::ev::RemoteLeft& e, double now);
    bool on(core::Session& session, const core::ev::RemoteTransform& e, double now);
    bool on(core::Session& session, const core::ev::EntityBound& e, double now);
    bool on(core::Session& session, const core::ev::EntityGone& e, double now);
    bool on(core::Session& session, const core::ev::MoneyDelta& e, double now);
    bool on(core::Session& session, const core::ev::MoneyState& e, double now);
    bool on(core::Session& session, const core::ev::TimeSync& e, double now);
    bool on(core::Session& session, const core::ev::ShelfDelta& e, double now);
    bool on(core::Session& session, const core::ev::ShelfContents& e, double now);
    bool on(core::Session& session, const core::ev::ShelfStock& e, double now);
    bool on(core::Session& session, const core::ev::WarehouseDelta& e, double now);
    bool on(core::Session& session, const core::ev::WarehouseContents& e, double now);
    bool on(core::Session& session, const core::ev::WarehouseStock& e, double now);
    bool on(core::Session& session, const core::ev::LockClaim& e, double now);
    bool on(core::Session& session, const core::ev::LockRelease& e, double now);
    bool on(core::Session& session, const core::ev::LockState& e, double now);
    bool on(core::Session& session, const core::ev::NozzlePose& e, double now);
    bool on(core::Session& session, const core::ev::CustomerSpawn& e, double now);
    bool on(core::Session& session, const core::ev::CustomerGone& e, double now);
    bool on(core::Session& session, const core::ev::AiTransforms& e, double now);
    bool on(core::Session& session, const core::ev::CustomerAnim& e, double now);
    bool on(core::Session& session, const core::ev::CustomerMontage& e, double now);
    bool on(core::Session& session, const core::ev::CustomerTask& e, double now);
    bool on(core::Session& session, const core::ev::CheckoutBasket& e, double now);
    bool on(core::Session& session, const core::ev::CheckoutResult& e, double now);
    bool on(core::Session& session, const core::ev::FieldValues& e, double now);
    bool on(core::Session& session, const core::ev::ForwardedCall& e, double now);
    bool on(core::Session& session, const core::ev::ActionRequest& e, double now);
    bool on(core::Session& session, const core::ev::ActionResult& e, double now);
    bool on(core::Session& session, const core::ev::ActionApplied& e, double now);
    bool on(core::Session& session, const core::ev::ItemSpawn& e, double now);
    bool on(core::Session& session, const core::ev::ItemAnnounce& e, double now);
    bool on(core::Session& session, const core::ev::ItemUpdate& e, double now);
    bool on(core::Session& session, const core::ev::ItemState& e, double now);
    bool on(core::Session& session, const core::ev::ItemTransforms& e, double now);
    bool on(core::Session& session, const core::ev::ItemGone& e, double now);
    bool on(core::Session& session, const core::ev::BuildingLevel& e, double now);
    bool on(core::Session& session, const core::ev::MapUnlocked& e, double now);
    bool on(core::Session& session, const core::ev::LevelState& e, double now);

    const platform::Config& m_config;
    ClientAuthority m_authority;
    EntityRegistry m_entities;
    PuppetManager m_puppets;
    MoneyShare m_money;
    ClockShare m_clock;
    ShelfShare m_shelves;
    WarehouseShare m_warehouse;
    StationLocks m_locks;
    NozzleShare m_nozzles;
    ItemShare m_items;
    CustomerShare m_customers;
    RemoteCheckout m_checkout;
    QueueNotifications m_notifications;
    FieldMirror m_field_mirror;
    CallForward m_call_forward;
    BuildingShare m_building;
    FuelPriceShare m_fuel_price;
    core::ActionHost m_action_host;
    core::ActionClient m_action_client;
};

} // namespace gsscoop::game
