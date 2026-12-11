#pragma once
// A client's player hitting a host customer's replica (a thrown product or bag). The replica's own
// reaction is skipped and the hit goes to the host, whose customer reacts; the montage and line then reach
// every player, the thrower included. Game thread only.
#include "core/session/Actions.h"
#include "core/Types.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace gsscoop::game
{

class CustomerShare;
class HookCall;
class PlayerActions;

class CustomerHits final : public SyncSystem
{
  public:
    CustomerHits(PlayerActions& actions, CustomerShare& customers) : m_actions(actions), m_customers(customers) {}

    void install(HookRegistry& hooks) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    std::string dump() const override;

  private:
    struct Hit
    {
        core::NetId customer{};
        float damage{};
    };
    static constexpr std::size_t k_max_queued = 8;

    bool on_damage(HookCall& call);                                                       // client
    core::ActionReply on_remote(core::PlayerId from, core::NetId customer, float damage); // host

    PlayerActions& m_actions;
    CustomerShare& m_customers;
    std::vector<Hit> m_outgoing;          // client
    std::map<core::NetId, double> m_last; // client: when each customer's last hit went out
    double m_now{};
    std::size_t m_sent{};
    std::size_t m_applied{};
};

} // namespace gsscoop::game
