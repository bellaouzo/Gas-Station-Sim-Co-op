#pragma once
// Host: announces every customer it spawns and every customer or car that goes away. Client: keeps
// the host's roster and, while its own spawning is skipped, shows the host's cars (docs/systems/customers.md).
// Game thread only.
#include "game/customers/replicas/CarReplicas.h"
#include "game/customers/replicas/WalkerReplicas.h"
#include "core/sync/CustomerRoster.h"
#include "core/sync/CustomerTasks.h"
#include "core/session/Session.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <set>
#include <string>
#include <unordered_map>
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

class CustomerShare
{
  public:
    void install(HookRegistry& hooks);
    // show_cars: a client whose own customer spawning is skipped shows the host's cars instead.
    void start(core::Role role, EntityRegistry& entities, bool show_cars);
    void stop();

    void tick(core::Session& session, double now);
    void on_join(core::Session& session, core::PlayerId id);  // host
    void on_spawn(const core::CustomerSpawnMsg& spawn);       // client
    void on_gone(core::NetId id);                             // client
    void on_transforms(const core::AiTransformsMsg& msg, double now);  // client
    void on_anim(const core::CustomerAnimMsg& anim);                   // client
    void on_montage(const core::CustomerMontageMsg& montage);          // client
    void on_task(const core::CustomerTaskMsg& task);                   // client
    void update(RC::Unreal::UWorld* world, double now);               // client: move the replicas

    const core::CustomerRoster& roster() const { return m_roster; }
    // What each customer is doing, and who is at which station.
    const core::CustomerTasks& tasks() const { return m_tasks; }
    bool showing_replicas() const { return m_show_cars; }
    // Host: a customer's pawn and its id.
    RC::Unreal::UObject* host_customer(core::NetId id) const;
    core::NetId customer_id(RC::Unreal::UObject* pawn) const;
    // Client: a host customer's replica and its id.
    RC::Unreal::UObject* replica(core::NetId id) const { return m_walkers.actor(id); }
    core::NetId replica_id(RC::Unreal::UObject* actor) const { return m_walkers.id_of(actor); }

  private:
    void track(RC::Unreal::UObject* controller);
    void scan_existing();
    void drop_dead(core::Session& session);
    void send_transforms(core::Session& session, double now);
    void poll_tasks(core::Session& session);
    void remove_local_customers();
    void on_montage_started(RC::Unreal::UObject* mesh, RC::Unreal::UObject* montage, float rate, float start);

    core::CustomerRoster m_roster;
    core::CustomerTasks m_tasks;
    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_actors;  // host only
    std::vector<core::Message> m_outgoing;
    std::set<std::string> m_montages_seen;  // host, for the first-time log line
    CarReplicas m_cars;        // client only
    WalkerReplicas m_walkers;  // client only
    EntityRegistry* m_entities{};
    core::Role m_role{core::Role::Host};
    bool m_running{};
    bool m_scanned{};
    bool m_show_cars{};
    bool m_cleared{};
    double m_next_check{};
    double m_next_send{};
    double m_next_task_poll{};
    std::uint32_t m_seq{};
};

} // namespace gsscoop::game
