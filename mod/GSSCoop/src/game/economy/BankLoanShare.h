#pragma once
// Loans taken from the PC's bank tab (docs/systems/money.md, "Bank loans"). A client's request is taken by
// a bank tab on the host, and the host's Event_LoanEnd_C deadline is copied to clients, whose own copy
// never counts down or ends by itself. The debt and its payments go through LoanShare. Game thread only.
#include "core/Every.h"
#include "core/session/Actions.h"
#include "core/sync/BankLoanSync.h"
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

class BankLoanShare final : public SyncSystem
{
  public:
    BankLoanShare(PlayerActions& actions, Notices& notices) : m_actions(actions), m_notices(notices) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override;
    std::string dump() const override;

  private:
    // host
    core::BankLoanStateMsg read_state();
    core::ActionReply on_take(core::PlayerId from, std::span<const std::uint8_t> args);
    // client
    void on_state(const core::BankLoanStateMsg& state, double now);
    void follow();
    void redraw_on_payment(RC::Unreal::UObject* event);
    bool block_request(HookCall& call);
    void send_requests(SyncContext& ctx);

    bool client() const { return m_running && m_role == core::Role::Client; }
    RC::Unreal::UObject* loan_event();

    PlayerActions& m_actions;
    Notices& m_notices;
    Wallet m_wallet;
    SingletonCache m_singletons;
    ReplicaSpawner m_classes;
    core::BankLoanHost m_host;
    core::BankLoanClient m_client;
    core::Every m_poll{0.25};
    std::vector<float> m_requests;
    std::optional<float> m_drawn_credits; // the debt the client's timer widget last showed
    double m_now{};
    bool m_following{};
};

} // namespace gsscoop::game
