#pragma once
// A client serving the host's customers at its register (docs/systems/shop.md, "Remote checkout").
// Host: sends the basket a customer puts on the counter, and pays and finishes that customer when a
// client's checkout of it ends. Client: makes the replica a queued customer of its own register, so the
// game's own checkout runs, then reports the result instead of paying locally. Game thread only.
#include "game/engine/ReplicaSpawn.h"
#include "core/protocol/Protocol.h"
#include "core/session/Session.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <map>
#include <set>
#include <string>
#include <utility>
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

    void tick(core::Session& session, double now);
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
        bool leaving{};       // the host customer moved on during a checkout here
        bool repaired{};      // the queue head was put back during this checkout
        std::string watched;  // last checkout state logged
    };

    std::vector<std::pair<core::NetId, RC::Unreal::UObject*>> registers();
    void poll_registers(double now);  // host
    void reset_registers();  // client
    core::NetId staged_at(RC::Unreal::UObject* station) const;  // client: host customer queued there
    bool on_task_result(HookCall& call);                                            // client
    void stage(Staged& s);
    void unstage(Staged& s);
    bool give_task(RC::Unreal::UObject* replica, RC::Unreal::UObject* station);
    void give_basket(RC::Unreal::UObject* replica, const core::CheckoutBasketMsg& basket);
    std::int32_t write_basket(RC::Unreal::UObject* station, const core::CheckoutBasketMsg& basket);
    void log_register(RC::Unreal::UObject* station, const char* when);
    void keep_at_head(Staged& s);    // client
    void watch_checkout(Staged& s);  // client

    std::map<core::NetId, Staged> m_staged;                  // client, by register
    std::map<core::NetId, core::CheckoutBasketMsg> m_pending;  // client: next basket, once the checkout ends
    std::map<core::NetId, core::CheckoutBasketMsg> m_sent;  // host, last basket per register
    std::vector<core::Message> m_outgoing;
    std::set<core::NetId> m_reported;  // client: customers whose result went to the host
    std::map<core::NetId, double> m_waiting_since;  // host: when a customer became next in line
    std::set<core::NetId> m_served;        // host: customers a client checked out
    std::set<core::NetId> m_allow_logged;  // client
    core::NetId m_allowing{core::k_no_entity};  // client: set while the register's use check runs
    RC::Unreal::UObject* m_register_class{};
    double m_next_poll{};
    double m_next_watch{};  // client
    bool m_registers_reset{};  // client
    ReplicaSpawner m_classes;
    EntityRegistry* m_entities{};
    CustomerShare* m_customers{};
    core::Role m_role{core::Role::Host};
    bool m_running{};
};

} // namespace gsscoop::game
