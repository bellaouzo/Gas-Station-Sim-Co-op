#pragma once
#include "Wallet.h"
#include "core/sync/MoneySync.h"
#include "core/session/Session.h"

namespace gsscoop::game
{

// One wallet for the whole session, owned by the host (docs/systems/money.md). Clients send every local
// change as a delta; the host adds it to its own wallet and broadcasts the result, which clients copy.
class MoneyShare
{
  public:
    void start(core::Role role);
    void stop();

    void tick(core::Session& session, double now);
    void on_join(core::Session& session, core::PlayerId id, double now);           // host
    void on_delta(core::Session& session, core::PlayerId from, float delta, double now);  // host
    void on_state(core::Session& session, float balance, double now);              // client

  private:
    void apply_state(core::Session& session, float balance, float local, double now);

    Wallet m_wallet;
    core::MoneySync m_sync;
    core::Role m_role{core::Role::Host};
    bool m_running{};
    bool m_first_state{true};
    bool m_watching{};
    bool m_mismatch_warned{};
};

} // namespace gsscoop::game
