#pragma once
// Client: lets the player fuel the host's customers at this game's pumps. The replica of the host
// customer at a pump becomes the pump's queued customer, so the nozzle and the fill work as for a real
// one; the result goes to the host, which pays. Game thread only.
#include "core/Every.h"
#include "core/protocol/CustomerMessages.h"
#include "core/protocol/MessageList.h"
#include "core/session/Outbox.h"
#include "core/sync/ServeClaims.h"
#include "game/engine/ReplicaSpawn.h"

#include <map>
#include <set>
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
class EntityRegistry;
class HookCall;
class HookRegistry;

class FuelClient
{
  public:
    void install(HookRegistry& hooks);
    void start(EntityRegistry& entities, CustomerShare& customers);
    // Takes the replicas out of the pump queues.
    void stop();
    // Like stop(), without touching game objects.
    void detach();

    void tick(double now, core::Outbox& out);
    // A host customer changed task: the pumps are looked at again on the next tick.
    void on_task(const core::CustomerTaskMsg& task);
    void on_customer_gone(core::NetId id); // before the replica goes
    // A replica's task ended here. Reports it if it was fuelled at a pump; true for any replica.
    bool on_task_result(HookCall& call);
    // For the Serve action: holding this pump's nozzle while a host customer is its queued customer.
    std::vector<core::ServeChange> take_serve_changes() { return m_serve.take(); }
    // The fuel cap's click is logged on the host too, so its own fill-ups show what a working one looks like.
    void set_in_session(bool on) { m_in_session = on; }
    void dump_state(std::vector<std::string>& out) const;

  private:
    struct Staged
    {
        core::NetId customer{core::k_no_entity};
        RC::Unreal::FWeakObjectPtr replica;
        RC::Unreal::FWeakObjectPtr car; // its replica car, once prepared
        bool logged_lost{};
    };

    void refresh();
    core::NetId wanted_at(core::NetId pump) const;
    bool stage(core::NetId pump, core::NetId customer);
    void unstage(core::NetId pump, Staged& staged);
    void keep_at_head(core::NetId pump, Staged& staged);
    RC::Unreal::UObject* bind_car(Staged& staged, RC::Unreal::UObject* replica);
    void prepare_car(RC::Unreal::UObject* car);
    void track_serving();
    void end_fill(core::NetId pump, core::NetId customer);
    bool is_replica_task(HookCall& call) const;
    bool staged_replica(RC::Unreal::UObject* actor) const; // queued at a pump and not reported yet
    // An object's name for the log, "none" for null.
    static std::string name_of(RC::Unreal::UObject* obj);
    static std::string child_actors(RC::Unreal::UObject* car);

    std::map<core::NetId, Staged> m_staged; // by pump
    std::set<core::NetId> m_reported;       // customers whose fill went to the host
    std::set<core::NetId> m_failed;         // customers that couldn't be staged
    core::MessageList m_outgoing;
    core::ServeTracker m_serve;
    core::Every m_refresh{0.5};
    bool m_refresh_now{};
    ReplicaSpawner m_classes;
    EntityRegistry* m_entities{};
    CustomerShare* m_customers{};
    bool m_running{};
    bool m_in_session{};
};

} // namespace gsscoop::game
