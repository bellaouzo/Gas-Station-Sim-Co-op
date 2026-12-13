#pragma once
// Client side of the remote checkout: stages the host's customers at this game's registers and reports
// each checkout's result instead of paying locally. Game thread only.
#include "core/Every.h"
#include "core/protocol/CustomerMessages.h"
#include "core/protocol/MessageList.h"
#include "core/session/Outbox.h"
#include "core/sync/ServeClaims.h"
#include "game/engine/ReplicaSpawn.h"
#include "StagedCustomer.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class CustomerShare;
class EntityRegistry;
class ItemShare;
class HookCall;
class HookRegistry;

class CheckoutClient
{
  public:
    void install(HookRegistry& hooks);
    void start(EntityRegistry& entities, CustomerShare& customers, const ItemShare& items);
    // Takes the replicas out of the register queues.
    void stop();
    // Like stop(), without touching game objects.
    void detach();

    void tick(double now, core::Outbox& out);
    void on_basket(const core::CheckoutBasketMsg& basket);
    void on_task(const core::CustomerTaskMsg& task);
    void on_customer_gone(core::NetId id); // before the replica goes
    // A replica's task ended here. Reports it if it was checked out here; true for any replica.
    bool on_task_result(HookCall& call);
    // For the Serve action: this client's checkout of a host customer started or stopped without a result.
    std::vector<core::ServeChange> take_serve_changes() { return m_serve.take(); }
    void dump_state(std::vector<std::string>& out) const;

  private:
    void reset_registers();
    void settle_queues(); // applies what waited for a checkout to end
    void end_checkout(const StagedCustomer& s);
    core::NetId staged_at(RC::Unreal::UObject* station) const; // host customer queued there
    bool is_replica_task(HookCall& call) const;
    bool on_task_start(HookCall& call); // true: blocked
    void log_register(RC::Unreal::UObject* station, const char* when);
    void track_serving();

    std::map<core::NetId, StagedCustomer> m_staged;           // by register
    std::map<core::NetId, core::CheckoutBasketMsg> m_pending; // next basket, once the checkout ends
    core::MessageList m_outgoing;
    std::set<core::NetId> m_reported; // customers whose result went to the host
    core::ServeTracker m_serve;
    std::set<core::NetId> m_allow_logged;
    core::NetId m_allowing{core::k_no_entity};     // set while the register's use check runs
    const RC::Unreal::UObject* m_allow_register{}; // the register running that check; compared, never read
    core::Every m_watch{0.5};
    bool m_registers_reset{};
    ReplicaSpawner m_classes;
    EntityRegistry* m_entities{};
    CustomerShare* m_customers{};
    const ItemShare* m_items{};
    bool m_running{};
};

} // namespace gsscoop::game
