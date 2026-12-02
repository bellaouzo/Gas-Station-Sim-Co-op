#pragma once
// A client serving the host's customers at its register (docs/systems/shop.md, "Remote checkout").
// Host: sends the basket a customer puts on the counter, and pays and finishes that customer when a
// client's checkout of it ends. Client: makes the replica a queued customer of its own register, so the
// game's own checkout runs, then reports the result instead of paying locally. Game thread only.
#include "ReplicaSpawn.h"
#include "core/Protocol.h"
#include "core/Session.h"

#include <Unreal/FWeakObjectPtr.hpp>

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

class RemoteCheckout
{
  public:
    void install(HookRegistry& hooks);
    void start(core::Role role, EntityRegistry& entities, CustomerShare& customers);
    void stop();
    // Like stop(), without touching game objects.
    void detach();

    void tick(core::Session& session);
    void on_join(core::Session& session, core::PlayerId id);                     // host
    void on_result(core::PlayerId from, const core::CheckoutResultMsg& result);  // host
    void on_basket(const core::CheckoutBasketMsg& basket);                       // client
    void on_task(const core::CustomerTaskMsg& task);                             // client
    void on_customer_gone(core::NetId id);                                       // client, before the replica goes

  private:
    // A host customer standing at one of this client's registers.
    struct Staged
    {
        core::CheckoutBasketMsg basket;
        RC::Unreal::FWeakObjectPtr replica;
        bool queued{};
        bool failed{};
    };

    void on_products_put(RC::Unreal::UObject* station, RC::Unreal::UObject* pawn);  // host
    bool on_task_result(HookCall& call);                                            // client
    void stage(Staged& s);
    void unstage(Staged& s);
    bool give_task(RC::Unreal::UObject* replica, RC::Unreal::UObject* station);
    void give_basket(RC::Unreal::UObject* replica, const core::CheckoutBasketMsg& basket);

    std::map<core::NetId, Staged> m_staged;                  // client, by register
    std::map<core::NetId, core::CheckoutBasketMsg> m_sent;  // host, last basket per register
    std::vector<core::Message> m_outgoing;
    std::set<core::NetId> m_reported;  // client: customers whose result went to the host
    ReplicaSpawner m_classes;
    EntityRegistry* m_entities{};
    CustomerShare* m_customers{};
    core::Role m_role{core::Role::Host};
    bool m_running{};
};

} // namespace gsscoop::game
