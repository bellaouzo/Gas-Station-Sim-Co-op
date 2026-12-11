#pragma once
// Timed challenges, the host's (docs/systems/quests.md, "Implemented: challenges"). The host sends what its
// challenge manager runs. A client's manager counts nothing itself and starts no challenge of its own; it
// is given the host's, with the counts and the timer, so the game's own challenge panel shows it.
#include "core/Every.h"
#include "core/protocol/QuestMessages.h"
#include "core/sync/ChallengeSync.h"
#include "game/engine/CachedObject.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class ChallengeShare final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    bool client_session() const { return m_running && m_role == core::Role::Client; }
    void host_poll(SyncContext& ctx, RC::Unreal::UObject* manager);
    void client_poll(SyncContext& ctx, RC::Unreal::UObject* manager, RC::Unreal::UObject* game_state);
    void apply(const std::vector<core::ChallengeStep>& steps, RC::Unreal::UObject* manager,
               RC::Unreal::UObject* game_state);

    SingletonCache m_singletons;
    core::Every m_poll{0.25};
    bool m_layout_ok{};

    // host
    core::ChallengeBroadcast m_broadcast;

    // client
    std::optional<core::ChallengeStateMsg> m_host;
    double m_host_at{};
    std::uint32_t m_started{};       // the host challenge last started here
    std::uint32_t m_finish_logged{}; // the host challenge last ended here
    bool m_applying{};
    bool m_held{}; // this game's own countdown to a challenge is held off
};

} // namespace gsscoop::game
