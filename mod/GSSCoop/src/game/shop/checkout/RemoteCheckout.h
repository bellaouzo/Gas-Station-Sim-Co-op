#pragma once
// A client serving the host's customers at its register (docs/systems/shop.md, "Remote checkout").
// Host: sends the basket a customer puts on the counter, and pays and finishes that customer when a
// client's checkout of it ends. Client: makes the replica a queued customer of its own register, so the
// game's own checkout runs, then reports the result instead of paying locally. Pumps work the same way
// (FuelClient), without a basket. Game thread only.
#include "CheckoutClient.h"
#include "CheckoutHost.h"
#include "core/Types.h"
#include "FuelClient.h"
#include "game/SyncSystem.h"

namespace gsscoop::game
{

class CustomerShare;
class HookRegistry;
class ItemShare;
class PlayerActions;
class PuppetManager;

class RemoteCheckout final : public SyncSystem
{
  public:
    RemoteCheckout(PlayerActions& actions, CustomerShare& customers, const PuppetManager& puppets,
                   const ItemShare& items)
        : m_actions(actions), m_customers(customers), m_puppets(puppets), m_items(items)
    {
    }

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void detach() override;
    void start(SyncContext& ctx) override;
    // Takes the replicas out of the register queues, so it runs before the customers stop.
    void stop() override;

    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override { m_host.on_join(ctx.out, id); }
    // before the puppet goes: it is the customer's assistant
    void on_left(SyncContext&, core::PlayerId id) override { m_host.on_player_left(id); }
    void dump_state(std::vector<std::string>& out, double now) const override;

  private:
    void on_customer_gone(core::NetId id) // before the replica goes
    {
        m_client.on_customer_gone(id);
        m_fuel.on_customer_gone(id);
    }

    PlayerActions& m_actions;
    CustomerShare& m_customers;
    const PuppetManager& m_puppets;
    const ItemShare& m_items;
    CheckoutHost m_host;
    CheckoutClient m_client;
    FuelClient m_fuel;
};

} // namespace gsscoop::game
