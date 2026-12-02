#pragma once
// Client: a host customer standing at one of this game's registers, as its replica in the register's
// queue. Game thread only.
#include "core/protocol/CustomerMessages.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <cstdint>
#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class CustomerShare;
class EntityRegistry;
class ReplicaSpawner;

class StagedCustomer
{
  public:
    StagedCustomer(core::CheckoutBasketMsg basket, EntityRegistry& entities, CustomerShare& customers,
                   ReplicaSpawner& classes);

    // Makes the replica a queued customer of the register, like GoToCash_C does for a real one.
    // True once it is queued.
    bool stage();
    void unstage();
    // While staged, the replica must stay the register's current user.
    void keep_at_head();
    // Logs the checkout's state each time it changes.
    void watch();

    const core::CheckoutBasketMsg& basket() const { return m_basket; }
    RC::Unreal::UObject* station() const;
    bool queued() const { return m_queued; }
    bool failed() const { return m_failed; }
    bool leaving() const { return m_leaving; }
    void leave() { m_leaving = true; }

  private:
    bool give_task(RC::Unreal::UObject* replica, RC::Unreal::UObject* station);
    void give_basket(RC::Unreal::UObject* replica);
    std::int32_t write_basket(RC::Unreal::UObject* station);
    void report_lost_head(RC::Unreal::UObject* station, RC::Unreal::UObject* replica, bool checkout);

    core::CheckoutBasketMsg m_basket;
    RC::Unreal::FWeakObjectPtr m_replica;
    EntityRegistry* m_entities;
    CustomerShare* m_customers;
    ReplicaSpawner* m_classes;
    bool m_queued{};
    bool m_failed{};
    bool m_leaving{};     // the host customer moved on during a checkout here
    bool m_logged_wait{};      // a lost queue head was logged while it waited
    bool m_logged_checkout{};  // and during the checkout
    std::string m_watched;  // last checkout state logged
};

} // namespace gsscoop::game
