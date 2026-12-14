#pragma once
#include "core/Every.h"
#include "core/sync/EchoGuard.h"
#include "core/sync/MoneySync.h"
#include "game/SyncSystem.h"
#include "Wallet.h"

#include <optional>

namespace gsscoop::core
{
struct MoneyDeltaMsg;
struct MoneyStateMsg;
} // namespace gsscoop::core

namespace gsscoop::game
{

// One wallet for the whole session, owned by the host (docs/systems/money.md). Clients send every local
// change as a delta; the host adds it to its own wallet and broadcasts the result, which clients copy.
class MoneyShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override;
    // A catch-up's money (a quest paying or taking credits) is the host's to change; it is taken back here.
    void before_replay(SyncContext& ctx) override;
    void after_replay(SyncContext& ctx) override;

    std::optional<float> known_balance() const { return m_sync.known(); }
    bool holding() const { return m_sync.held().has_value(); }

  private:
    void on_delta(SyncContext& ctx, core::PlayerId from, const core::MoneyDeltaMsg& msg); // host
    void on_state(SyncContext& ctx, const core::MoneyStateMsg& msg);                      // client
    void apply_state(SyncContext& ctx, float balance, float local, double now);
    void send_delta(SyncContext& ctx, float delta); // client

    Wallet m_wallet;
    core::MoneySync m_sync;
    core::EchoGuard m_echo;
    core::ChangeSeq m_seq;
    // GetMoney is a ProcessEvent call, too much for every frame.
    core::Every m_poll{0.1};
    bool m_unreadable{}; // the held balance waits for the wallet, not for an answer
    bool m_first_state{true};
    bool m_watching{};
    bool m_mismatch_warned{};
    std::optional<float> m_replay_base;
};

} // namespace gsscoop::game
