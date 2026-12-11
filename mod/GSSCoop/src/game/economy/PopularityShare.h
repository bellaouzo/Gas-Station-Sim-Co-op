#pragma once
// Station popularity a client's own player changes (docs/systems/satisfaction.md). The host owns popularity
// and the field mirror puts a client's copy back; a change only the client's player can cause (littering,
// hurting a customer) is sent to the host, which applies it so everyone gets it. Clients also pick the
// HUD's plus or minus animation from the values themselves, since the mirror's redraw carries no sign, and
// play the host's level-up cutscene. Game thread only.
#include "core/session/Actions.h"
#include "core/sync/PopularitySync.h"
#include "game/SyncSystem.h"
#include "LevelUpCutscene.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::game
{

class HookCall;
class PlayerActions;

class PopularityShare final : public SyncSystem
{
  public:
    explicit PopularityShare(PlayerActions& actions) : m_actions(actions) {}

    void install(HookRegistry& hooks) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    std::string dump() const override;

  private:
    static constexpr std::size_t k_max_queued = 16;

    void on_changed(HookCall& call);                                                   // client
    void on_hud(HookCall& call);                                                       // client
    core::ActionReply on_remote(core::PlayerId from, const core::PopularityChange& c); // host

    PlayerActions& m_actions;
    LevelUpCutscene m_level_up;                     // client
    std::vector<core::PopularityChange> m_outgoing; // client
    std::optional<core::PopularityReading> m_shown; // client: what the HUD last drew
    std::size_t m_sent{};
    std::size_t m_applied{};
};

} // namespace gsscoop::game
