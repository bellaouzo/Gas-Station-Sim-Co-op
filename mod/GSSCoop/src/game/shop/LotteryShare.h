#pragma once
// The lottery machine (docs/systems/machines.md, "Implemented: lottery"). The host's machine runs the only
// round: a client's presses on the machine's screen are replayed on the host's screen, and clients show the
// host's machine and screen. Game thread only.
#include "core/Every.h"
#include "core/protocol/LotteryMessages.h"
#include "core/session/Actions.h"
#include "core/sync/LotterySync.h"
#include "game/engine/CachedObject.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::game
{

class PlayerActions;

class LotteryShare final : public SyncSystem
{
  public:
    explicit LotteryShare(PlayerActions& actions) : m_actions(actions) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    static constexpr double k_poll_interval = 0.25;
    static constexpr std::size_t k_max_queued = 8;

    bool host() const { return m_role == core::Role::Host; }
    RC::Unreal::UObject* machine(double now);
    bool on_press(core::LotteryButton button);                                          // client
    core::ActionReply on_remote_press(core::PlayerId from, core::LotteryButton button); // host
    void host_tick(SyncContext& ctx);
    void client_tick(SyncContext& ctx);

    PlayerActions& m_actions;
    CachedObject m_machine;
    core::Every m_poll{k_poll_interval};
    std::optional<core::LotteryScreenMsg> m_sent;  // host
    std::optional<core::LotteryScreenMsg> m_host;  // client: the host's latest
    std::optional<core::LotteryScreenMsg> m_shown; // client: what its screen was last redrawn for
    std::vector<core::LotteryButton> m_presses;    // client, not sent yet
    double m_now{};
    bool m_replaying{};
    bool m_warned_missing{};
    std::size_t m_forwarded{};
    std::size_t m_replayed{};
    std::size_t m_redraws{};
};

} // namespace gsscoop::game
