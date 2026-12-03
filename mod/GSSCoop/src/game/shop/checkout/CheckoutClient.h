#pragma once
// Client side of the remote checkout: stages the host's customers at this game's registers and reports
// each checkout's result instead of paying locally. Game thread only.
#include "core/protocol/Protocol.h"
#include "game/engine/ReplicaSpawn.h"
#include "StagedCustomer.h"

#include <map>
#include <set>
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

class CheckoutClient
{
  public:
    // For the Serve action (core/sync/ServeClaims.h): this client's checkout of a host customer started
    // or stopped without a result.
    struct ServeChange
    {
        core::NetId customer{core::k_no_entity};
        core::NetId station{core::k_no_entity};
        bool serving{};
    };

    void install(HookRegistry& hooks);
    void start(EntityRegistry& entities, CustomerShare& customers);
    // Takes the replicas out of the register queues.
    void stop();
    // Like stop(), without touching game objects.
    void detach();

    void tick(double now, std::vector<core::Message>& out);
    void on_basket(const core::CheckoutBasketMsg& basket);
    void on_task(const core::CustomerTaskMsg& task);
    void on_customer_gone(core::NetId id);  // before the replica goes
    // A replica's task ended here. Reports it if it was checked out here; true for any replica.
    bool on_task_result(HookCall& call);
    std::vector<ServeChange> take_serve_changes();

  private:
    void reset_registers();
    void settle_queues();  // applies what waited for a checkout to end
    core::NetId staged_at(RC::Unreal::UObject* station) const;  // host customer queued there
    bool is_replica_task(HookCall& call) const;
    void log_register(RC::Unreal::UObject* station, const char* when);
    void track_serving();

    std::map<core::NetId, StagedCustomer> m_staged;            // by register
    std::map<core::NetId, core::CheckoutBasketMsg> m_pending;  // next basket, once the checkout ends
    std::vector<core::Message> m_outgoing;
    std::set<core::NetId> m_reported;  // customers whose result went to the host
    std::map<core::NetId, core::NetId> m_serving;  // customer -> register, while the host thinks we serve it
    std::vector<ServeChange> m_serve_changes;
    std::set<core::NetId> m_allow_logged;
    core::NetId m_allowing{core::k_no_entity};  // set while the register's use check runs
    double m_next_watch{};
    bool m_registers_reset{};
    ReplicaSpawner m_classes;
    EntityRegistry* m_entities{};
    CustomerShare* m_customers{};
    bool m_running{};
};

} // namespace gsscoop::game
