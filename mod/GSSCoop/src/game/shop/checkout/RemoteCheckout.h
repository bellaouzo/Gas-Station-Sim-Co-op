#pragma once
// A client serving the host's customers at its register (docs/systems/shop.md, "Remote checkout").
// Host: sends the basket a customer puts on the counter, and pays and finishes that customer when a
// client's checkout of it ends. Client: makes the replica a queued customer of its own register, so the
// game's own checkout runs, then reports the result instead of paying locally. Game thread only.
#include "CheckoutClient.h"
#include "CheckoutHost.h"
#include "core/protocol/Protocol.h"
#include "core/session/Session.h"

namespace gsscoop::game
{

class CustomerShare;
class EntityRegistry;
class HookRegistry;

class RemoteCheckout
{
  public:
    void install(HookRegistry& hooks) { m_client.install(hooks); }
    void start(core::Role role, EntityRegistry& entities, CustomerShare& customers);
    void stop();
    // Like stop(), without touching game objects.
    void detach();

    void tick(core::Session& session, double now);
    void on_join(core::Session& session, core::PlayerId id) { m_host.on_join(session, id); }
    void on_result(core::PlayerId from, const core::CheckoutResultMsg& result) { m_host.on_result(from, result); }
    void on_basket(const core::CheckoutBasketMsg& basket) { m_client.on_basket(basket); }
    void on_task(const core::CustomerTaskMsg& task) { m_client.on_task(task); }
    void on_customer_gone(core::NetId id) { m_client.on_customer_gone(id); }  // before the replica goes

  private:
    CheckoutHost m_host;
    CheckoutClient m_client;
    core::Role m_role{core::Role::Host};
};

} // namespace gsscoop::game
