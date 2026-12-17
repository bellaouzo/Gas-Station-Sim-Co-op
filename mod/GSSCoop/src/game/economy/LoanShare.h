#pragma once
// The prologue loan and bank loans (docs/systems/money.md, "Credits and the prologue loan"). The host's
// credits and its Event_LoanPrologueEnd_C timer, which the PC's bank tab runs too, are the only real ones:
// clients copy both, start the event when they have none, undo credit changes their own quests make, and
// send their loan payments to the host. Game thread only.
#include "core/Every.h"
#include "core/session/Actions.h"
#include "core/sync/LoanSync.h"
#include "game/engine/CachedObject.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/SyncSystem.h"
#include "Wallet.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookCall;
class Notices;
class PlayerActions;

class LoanShare final : public SyncSystem
{
  public:
    LoanShare(PlayerActions& actions, Notices& notices) : m_actions(actions), m_notices(notices) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override;
    std::string dump() const override;

  private:
    // host
    std::optional<core::LoanStateMsg> read_state();
    core::ActionReply on_pay(core::PlayerId from, std::span<const std::uint8_t> args);
    // client
    void on_state(const core::LoanStateMsg& state, double now);
    void follow_credits();
    void follow_timer();
    bool block_pay(HookCall& call);
    void guard_money(bool after, const char* what);
    void send_requests(SyncContext& ctx);

    bool client() const { return m_running && m_role == core::Role::Client; }
    bool idle() const;
    RC::Unreal::UObject* loan_event();
    void redraw(RC::Unreal::UObject* event);

    PlayerActions& m_actions;
    Notices& m_notices;
    Wallet m_wallet;
    SingletonCache m_singletons;
    ReplicaSpawner m_classes;
    core::LoanHost m_host;
    core::LoanClient m_client;
    core::Every m_poll{0.25};
    core::Every m_idle{1.0}; // the poll while there is no loan
    std::vector<float> m_requests;
    std::optional<float> m_money_before;
    std::optional<float> m_applied; // the host's credits as last applied here
    double m_now{};
    bool m_following{};
};

} // namespace gsscoop::game
