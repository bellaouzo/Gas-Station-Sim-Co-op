#pragma once
// Doors, levers and switches in the world follow the host (docs/systems/world.md, "Doors, levers and
// switches"). A client's click is made on the host instead, so the host's AI sees it; the host sends every
// state and clients change theirs with the game's own functions. Game thread only.
#include "core/Every.h"
#include "core/protocol/ToggleMessages.h"
#include "core/session/Actions.h"
#include "core/sync/ToggleSync.h"
#include "game/mirror/MirrorTargets.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <span>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class PlayerActions;
struct ToggleEntry;

class ToggleShare final : public SyncSystem
{
  public:
    explicit ToggleShare(PlayerActions& actions) : m_actions(actions) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override;
    std::string dump() const override;

  private:
    struct Placed
    {
        std::uint8_t row{};
        core::Vec3 pos;
        RC::Unreal::FWeakObjectPtr actor;
    };

    bool blocks(std::uint8_t row, RC::Unreal::UObject* actor); // client
    void send_clicks(SyncContext& ctx);                        // client
    void follow_host(double now);                              // client
    void follow_one(const core::ToggleState& target, double now);
    void send_changes(SyncContext& ctx);                                                        // host
    core::ActionReply on_request(core::PlayerId from, std::span<const std::uint8_t> args);      // host
    bool unlock_for(core::PlayerId from, const ToggleEntry& entry, RC::Unreal::UObject* actor); // host

    void rescan(double now);
    RC::Unreal::UObject* find(std::uint8_t row, const core::Vec3& pos) const;
    std::vector<core::ToggleState> read_all(double now);
    RC::Unreal::UObject* game_state(double now) { return m_singletons.find(L"GSSGameState", now); }
    bool first_problem(std::uint8_t row, int kind) { return m_problems.first(row, kind); }

    PlayerActions& m_actions;
    core::ToggleBroadcast m_sent;
    core::ToggleTargets m_targets;
    std::vector<Placed> m_placed;
    std::vector<core::ToggleClickArgs> m_clicks;
    SingletonCache m_singletons;
    ProblemLog m_problems;
    double m_now{};
    core::Every m_scan{5.0};
    core::Every m_read{0.25};
    bool m_applying{};
    bool m_mute{};           // the entry's mute_while_applying is skipped
    bool m_mute_customers{}; // client: the host's customers are shown here
};

} // namespace gsscoop::game
