#pragma once
// Repair cars of the host's customers (docs/systems/garage.md). The host sends each repair car's parts and
// lift; a client sets its replica's parts to match, and a part its player fixes there is fixed on the host,
// which pays when the job ends. A client's lift button is pressed on the host's lift, and its own lift moves
// with the host's. Runs with ShareCustomers. Game thread only.
#include "core/Every.h"
#include "core/session/Actions.h"
#include "core/sync/GarageSync.h"
#include "game/SyncSystem.h"
#include "LiftScreens.h"
#include "RepairStats.h"
#include "RestoredLifts.h"

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class CustomerShare;
class EntityRegistry;
class PlayerActions;

class GarageShare final : public SyncSystem
{
  public:
    GarageShare(PlayerActions& actions, CustomerShare& customers)
        : m_actions(actions), m_customers(customers), m_stats(customers)
    {
    }

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override; // host
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    std::string dump() const override;

    // The car and part this machine's player is repairing, as last polled; k_no_entity if none.
    core::NetId repairing_car() const { return m_fixing_car; }
    std::uint8_t repairing_part() const { return m_fixing_part; }
    // A repair car by id: the host's own car, or its replica on a client.
    RC::Unreal::UObject* repair_car(core::NetId vehicle) const;

  private:
    struct Shown
    {
        RC::Unreal::FWeakObjectPtr actor;
        core::EntityHandle key{};
    };
    struct Press
    {
        core::NetId lift{core::k_no_entity};
        std::uint8_t button{};
    };

    // host
    void poll(SyncContext& ctx);
    core::ActionReply on_fix(core::PlayerId from, core::NetId vehicle, std::size_t part, bool success);
    core::ActionReply on_lift(core::PlayerId from, core::NetId lift, int button);
    core::ActionReply on_busy(core::PlayerId from, core::NetId vehicle, std::uint8_t part);
    // both: another player's parts can't be clicked here
    void lock_parts(const std::vector<RC::Unreal::UObject*>& parts);
    // client
    bool on_press(RC::Unreal::UObject* lift, RC::Unreal::UObject* component);
    void send_presses(SyncContext& ctx);
    void apply(SyncContext& ctx);
    void apply_lifts(SyncContext& ctx);
    void seat_cars(SyncContext& ctx);
    bool can_press(RC::Unreal::UObject* lift, RC::Unreal::UObject* component) const;
    void report(SyncContext& ctx, core::NetId vehicle, std::size_t part, bool success);
    void send_busy(SyncContext& ctx, core::NetId vehicle, std::uint8_t part);
    core::EntityHandle key_of(core::NetId vehicle, RC::Unreal::UObject* actor);

    PlayerActions& m_actions;
    CustomerShare& m_customers;
    core::GarageHost m_host;
    core::GarageClient m_client;
    core::GarageFixers m_fixers; // host: what each client is repairing
    RepairStats m_stats;         // host: who gets the stats of a finished job
    RestoredLifts m_restored;    // host
    LiftScreens m_screens;       // client
    std::vector<RC::Unreal::FWeakObjectPtr> m_locked;
    EntityRegistry* m_entities{};
    RC::Unreal::FWeakObjectPtr m_pawn;
    std::map<core::NetId, Shown> m_shown;        // client
    std::map<core::NetId, bool> m_lifts_up;      // client: lifts moved here, and which way
    std::map<core::NetId, core::NetId> m_seated; // client: lifts given a host car here, and which
    std::vector<Press> m_presses;                // client
    std::set<core::NetId> m_mismatch_logged;     // client
    std::set<core::NetId> m_parts_logged;        // client
    std::set<core::NetId> m_lifts_down;          // client: lifts seen down with a host car on them
    core::NetId m_fixing_car{core::k_no_entity}; // the part this player is repairing; a client sends changes
    std::uint8_t m_fixing_part{core::k_no_part};
    core::EntityHandle m_next_key{1};
    core::Every m_poll{0.25};
    // Host: with no repair car, no car on a lift and no minigame open here, the poll's searches run this
    // often instead.
    core::Every m_idle_poll{1.0};
    bool m_idle{};
    RC::Unreal::FWeakObjectPtr m_garage_bp; // the garage building, for its part outlines
    core::Every m_find_garage{5.0};
    bool m_outline_logged{};
};

} // namespace gsscoop::game
