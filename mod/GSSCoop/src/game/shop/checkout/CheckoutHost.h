#pragma once
// Host side of the remote checkout: sends the basket a customer puts on the counter, marks the customer
// as served while a client checks it out (the Serve action), and pays and finishes it when that
// checkout ends. Game thread only.
#include "core/Every.h"
#include "core/protocol/CustomerMessages.h"
#include "core/session/Actions.h"
#include "core/session/Outbox.h"
#include "core/sync/ServeClaims.h"
#include "game/mirror/MirrorTargets.h"

#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class CustomerShare;
class EntityRegistry;
class HookRegistry;
class PuppetManager;

class CheckoutHost
{
  public:
    void install(HookRegistry& hooks);
    void start(EntityRegistry& entities, CustomerShare& customers, const PuppetManager& puppets);
    // Takes the clients' puppets off the customers they were serving.
    void stop();
    // Like stop(), without touching game objects.
    void detach();

    void tick(double now, core::Outbox& out);
    void on_join(core::Outbox& out, core::PlayerId id) const;
    void on_result(core::PlayerId from, const core::CheckoutResultMsg& result);
    // The Serve action: a client's checkout of a host customer started or stopped.
    core::ActionReply on_serve(core::PlayerId from, core::NetId customer, std::span<const std::uint8_t> args);
    void on_player_left(core::PlayerId id);
    void dump_state(std::vector<std::string>& out, double now) const;

  private:
    void poll_registers(double now, core::Outbox& out);
    core::ActionReply claim(core::PlayerId from, core::NetId customer, core::NetId station);
    void release(core::PlayerId player, core::NetId customer, std::string_view why);
    // Puts a client's puppet back as the assistant if the host's game cleared it.
    void poll_claims();
    RC::Unreal::UObject* task_at(core::NetId customer, core::NetId station) const;
    // What to pay for a client's fill, checked against this game's own fuel price.
    float fuel_pay(core::PlayerId from, const core::CheckoutResultMsg& result, RC::Unreal::UObject* pump);

    std::map<core::NetId, core::CheckoutBasketMsg> m_sent; // last basket per register
    std::map<core::NetId, double> m_waiting_since;         // when a customer became next in line
    std::set<core::NetId> m_served;                        // customers a client checked out
    core::ServeClaims m_claims;                            // customers a client is checking out now
    std::set<core::NetId> m_claim_logged;                  // claims whose assistant was lost, logged once
    core::Every m_poll{0.5};
    bool m_poll_now{};
    double m_now{};
    SingletonCache m_singletons;
    EntityRegistry* m_entities{};
    CustomerShare* m_customers{};
    const PuppetManager* m_puppets{};
    bool m_running{};
};

} // namespace gsscoop::game
