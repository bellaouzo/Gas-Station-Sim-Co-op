#pragma once
// Loans taken from the PC's bank tab (docs/systems/money.md, "Bank loans"). A client's request is taken by
// a bank tab on the host. The debt, its payments and its deadline event go through LoanShare. Game thread
// only.
#include "core/session/Actions.h"
#include "core/sync/BankLoanSync.h"
#include "game/engine/CachedObject.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/SyncSystem.h"
#include "Wallet.h"

#include <cstdint>
#include <span>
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
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;

  private:
    // host
    core::ActionReply on_take(core::PlayerId from, std::span<const std::uint8_t> args);
    // client
    bool block_request(HookCall& call);
    void send_requests(SyncContext& ctx);

    bool client() const { return m_running && m_role == core::Role::Client; }
    RC::Unreal::UObject* loan_event();

    PlayerActions& m_actions;
    Notices& m_notices;
    Wallet m_wallet;
    SingletonCache m_singletons;
    ReplicaSpawner m_classes;
    std::vector<float> m_requests;
    double m_now{};
};

} // namespace gsscoop::game
