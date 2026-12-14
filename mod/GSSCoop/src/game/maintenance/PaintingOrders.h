#pragma once
// The station painting service ordered on the office PC's Services tab (docs/systems/services.md). A
// client's order is made on the host: the host charges the shared wallet and queues the painters' truck,
// whose painter refreshes the host's walls; the walls reach clients through the wall paint sync. Game
// thread only.
#include "core/Every.h"
#include "core/session/Actions.h"
#include "core/sync/PaintingOrder.h"
#include "game/economy/Wallet.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/SyncSystem.h"

#include <span>
#include <string>

namespace gsscoop::game
{

class DeliveryShare;
class HookCall;
class Notices;
class PlayerActions;

class PaintingOrders final : public SyncSystem
{
  public:
    PaintingOrders(PlayerActions& actions, Notices& notices, const DeliveryShare& delivery)
        : m_actions(actions), m_notices(notices), m_delivery(delivery)
    {
    }

    void install(HookRegistry& hooks) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    std::string dump() const override;

  private:
    bool on_click(HookCall& call);          // client
    void on_local_order();                  // client: an order that ran in this game (gamepad, or refused)
    bool take_local_truck();                // client
    void send(SyncContext& ctx, bool paid); // client
    core::ActionReply on_request(core::PlayerId from, std::span<const std::uint8_t> args); // host
    bool charge(float cost);                                                               // host

    PlayerActions& m_actions;
    Notices& m_notices;
    const DeliveryShare& m_delivery;
    ReplicaSpawner m_loader;
    Wallet m_wallet;
    core::PaintingAsk m_ask;
    core::Every m_check{1.0};
    double m_now{};
    double m_watch_until{}; // client: looking for this game's own truck after a gamepad order
    bool m_want{};          // client: a click to send
    bool m_paid{};          // client: a gamepad order this game paid for, to send
    int m_orders{};         // host: client orders made here this session
};

} // namespace gsscoop::game
