#pragma once
// The garbage truck ordered on the office PC (docs/systems/maintenance.md, "the garbage truck order"). A
// client's order is made on the host: the host queues its truck, which empties the shared bins, and fires
// OnTrashTruckOrdered for its quests. Game thread only.
#include "core/Every.h"
#include "core/session/Actions.h"
#include "core/sync/GarbageOrder.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/quests/LocalAchievements.h"
#include "game/SyncSystem.h"

#include <span>
#include <string>

namespace gsscoop::game
{

class Notices;
class PlayerActions;

class GarbageOrders final : public SyncSystem
{
  public:
    GarbageOrders(PlayerActions& actions, Notices& notices) : m_actions(actions), m_notices(notices) {}

    void install(HookRegistry& hooks) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    std::string dump() const override;

  private:
    bool on_click();             // client
    void on_local_order();       // client: the gamepad's order, which ran in this game
    void send(SyncContext& ctx); // client
    void on_answer(const core::ActionOutcome& outcome, bool clicked);                      // client
    void drop_local_truck(double now);                                                     // client
    core::ActionReply on_request(core::PlayerId from, std::span<const std::uint8_t> args); // host

    PlayerActions& m_actions;
    Notices& m_notices;
    ReplicaSpawner m_loader;
    core::GarbageAsk m_ask;
    core::Every m_check{1.0};
    double m_now{};
    double m_drop_until{};
    bool m_want{};
    bool m_clicked{}; // client: the order was skipped here, so the game didn't grant its achievement
    int m_orders{};   // host: client orders made here this session
    LocalAchievements m_achievements{"garbage"};
};

} // namespace gsscoop::game
