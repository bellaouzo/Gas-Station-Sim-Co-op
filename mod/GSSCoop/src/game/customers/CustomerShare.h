#pragma once
// Host: announces every customer it spawns and every customer or car that goes away. Client: keeps
// the host's roster and, while its own spawning is skipped, shows the host's cars (docs/systems/customers.md).
// Game thread only.
#include "core/Every.h"
#include "core/protocol/CustomerMessages.h"
#include "core/protocol/MessageList.h"
#include "core/sync/CarJumps.h"
#include "core/sync/CustomerRoster.h"
#include "core/sync/CustomerTasks.h"
#include "core/sync/ItemMotion.h"
#include "core/sync/SeatedPoses.h"
#include "game/customers/CustomerTaskRead.h"
#include "game/customers/replicas/CustomerReplicas.h"
#include "game/mirror/CustomerLookup.h"
#include "game/SyncSystem.h"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EntityRegistry;
class HookRegistry;

class CustomerShare final : public SyncSystem, public CustomerLookup
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    // A client whose own customer spawning is skipped shows the host's cars instead.
    void start(SyncContext& ctx) override;
    void stop() override;

    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    // client: move the replicas
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void dump_state(std::vector<std::string>& out, double now) const override;

    const core::CustomerRoster& roster() const { return m_roster; }
    // What each customer is doing, and who is at which station.
    const core::CustomerTasks& tasks() const { return m_tasks; }
    bool showing_replicas() const { return m_show_cars; }
    // Host: also send the animations of the pawns this returns an id for (the workers).
    void also_animate(std::function<core::NetId(core::EntityHandle)> id_of) { m_other_id = std::move(id_of); }
    // Host: a customer's pawn and its id.
    RC::Unreal::UObject* host_customer(core::NetId id) const { return host_actor(id, true); }
    core::NetId customer_id(RC::Unreal::UObject* pawn) const override;
    // Host: one live car by the id clients know it by, and the id of a car.
    RC::Unreal::UObject* host_car(core::NetId id) const { return host_actor(id, false); }
    core::NetId host_car_id(RC::Unreal::UObject* car) const;
    // Client: a host customer's replica and its id.
    RC::Unreal::UObject* replica(core::NetId id) const override { return m_replicas.actor(id); }
    core::NetId replica_id(RC::Unreal::UObject* actor) const { return m_replicas.id_of(actor); }
    // Client: the replica of a host customer's car, if it came by car.
    RC::Unreal::UObject* replica_car(core::NetId id) const;
    // Host: every live car with the id clients know it by.
    std::vector<std::pair<core::NetId, RC::Unreal::UObject*>> host_cars() const;
    // Client: a car's replica by the car's own id.
    RC::Unreal::UObject* replica_vehicle(core::NetId vehicle) const { return m_replicas.car(vehicle); }
    // Client: the host still has this car, whether its replica is shown yet or not.
    bool knows_vehicle(core::NetId vehicle) const { return m_replicas.has_car(vehicle); }
    // Client: after a game call that may have moved a car's replica, puts it back on the host's pose.
    void put_back_car(core::NetId vehicle) { m_replicas.put_back_car(vehicle); }

  private:
    void on_spawn(const core::CustomerSpawnMsg& spawn);               // client
    void on_gone(core::NetId id);                                     // client
    void on_transforms(const core::AiTransformsMsg& msg, double now); // client
    void on_snap(const core::AiSnapMsg& msg, double now);             // client
    void on_teleport(RC::Unreal::UObject* movement);                  // host
    void on_anim(const core::CustomerAnimMsg& anim);                  // client
    void on_montage(const core::CustomerMontageMsg& montage);         // client
    void on_task(const core::CustomerTaskMsg& task);                  // client
    void track(RC::Unreal::UObject* controller);
    void scan_existing();
    void drop_dead(SyncContext& ctx);
    void add_late_cars(SyncContext& ctx);
    void send_transforms(SyncContext& ctx, double now);
    void poll_tasks(SyncContext& ctx);
    core::NetId animated_id(RC::Unreal::UObject* pawn) const;
    core::NetId car_id_of(core::NetId customer) const;
    void on_montage_started(RC::Unreal::UObject* mesh, RC::Unreal::UObject* montage, float rate, float start);
    RC::Unreal::UObject* host_actor(core::NetId id, bool customer) const;
    // Host: everything kept for a customer or car that is gone.
    void forget(core::NetId id);
    // The text after the last dot of a class path, for the log.
    static std::string short_name(const std::string& path);

    core::CustomerRoster m_roster;
    core::CustomerTasks m_tasks;
    TaskArrivals m_arrivals;
    TaskReader m_task_reader;                                                    // host
    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_actors; // host only
    std::unordered_map<core::NetId, RC::Unreal::FWeakObjectPtr> m_by_id;         // host: the same actors by id
    std::map<core::NetId, core::FlagPoseGate> m_sent; // host: the pose and flags clients last got
    core::CarJumps m_jumps;                           // host
    core::SeatSkip m_seat_skip;                       // host
    core::SeatFollow m_seat_follow;                   // client
    core::AiTransformsMsg m_poses;                    // host: the poses of one send, kept for its storage
    core::AiTransformsMsg m_filled;                   // client: the same for one message with its seats put back
    core::MessageList m_outgoing;
    std::function<core::NetId(core::EntityHandle)> m_other_id;
    std::set<std::string> m_montages_seen; // host, for the first-time log line
    CustomerReplicas m_replicas;           // client only
    EntityRegistry* m_entities{};
    bool m_scanned{};
    bool m_show_cars{};
    bool m_dead_seen{}; // host: the pose send met a destroyed actor
    core::Every m_check{0.5};
    core::Every m_send{core::k_send_interval};
    core::Every m_task_poll{0.1};
    std::uint32_t m_seq{};
};

} // namespace gsscoop::game
