#pragma once
// A client serving the host's customers at its register (docs/systems/shop.md, "Remote checkout").
// Host: sends the basket a customer puts on the counter, and pays and finishes that customer when a
// client's checkout of it ends. Client: makes the replica a queued customer of its own register, so the
// game's own checkout runs, then reports the result instead of paying locally. Pumps work the same way
// (FuelClient), without a basket. Game thread only.
#include "CheckoutClient.h"
#include "CheckoutHost.h"
#include "FuelClient.h"
#include "core/protocol/Protocol.h"
#include "core/session/Session.h"

#include <span>
#include <vector>

namespace gsscoop::game
{

class CustomerShare;
class EntityRegistry;
class HookRegistry;
class PuppetManager;

class RemoteCheckout
{
  public:
    void install(HookRegistry& hooks);
    void start(core::Role role, EntityRegistry& entities, CustomerShare& customers, const PuppetManager& puppets);
    void stop();
    // Like stop(), without touching game objects.
    void detach();

    void tick(core::Session& session, double now);
    void on_join(core::Session& session, core::PlayerId id) { m_host.on_join(session, id); }
    void on_result(core::PlayerId from, const core::CheckoutResultMsg& result) { m_host.on_result(from, result); }
    core::ActionReply on_serve(core::PlayerId from, core::NetId customer, std::span<const std::uint8_t> args)
    {
        return m_host.on_serve(from, customer, args);
    }
    void on_player_left(core::PlayerId id) { m_host.on_player_left(id); }
    // Client: Serve requests to send, from the registers and the pumps.
    std::vector<core::ServeChange> take_serve_changes()
    {
        auto changes = m_client.take_serve_changes();
        for (const auto& change : m_fuel.take_serve_changes())
        {
            changes.push_back(change);
        }
        return changes;
    }
    void on_basket(const core::CheckoutBasketMsg& basket) { m_client.on_basket(basket); }
    void on_task(const core::CustomerTaskMsg& task) { m_client.on_task(task); }
    void on_customer_gone(core::NetId id)  // before the replica goes
    {
        m_client.on_customer_gone(id);
        m_fuel.on_customer_gone(id);
    }

  private:
    CheckoutHost m_host;
    CheckoutClient m_client;
    FuelClient m_fuel;
    core::Role m_role{core::Role::Host};
};

} // namespace gsscoop::game
