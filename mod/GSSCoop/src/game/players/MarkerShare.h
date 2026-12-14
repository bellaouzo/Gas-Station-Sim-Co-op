#pragma once
// Markers (docs/systems/ui.md, "Markers"): the marker key traces from this player's camera and puts a marker
// on what it hits, and the host passes it on to everyone. Each machine keeps every player's latest one for
// the HUD. Game thread only.
#include "core/protocol/MarkerMessages.h"
#include "core/sync/Markers.h"
#include "game/SyncSystem.h"
#include "game/ui/hud/HudFrame.h"

#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class PuppetManager;

class MarkerShare final : public SyncSystem
{
  public:
    explicit MarkerShare(const PuppetManager& puppets) : m_puppets(puppets) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    std::string dump() const override;

    // The marker key went down; the trace runs on the next update.
    void request() { m_wanted = true; }
    std::vector<MarkerTag> markers(double now) const;

  private:
    void mark(RC::Unreal::UObject* pawn, double now);
    core::MarkerTarget target_of(RC::Unreal::UObject* actor) const;
    void on_marker(SyncContext& ctx, core::PlayerId from, const core::PlayerMarkerMsg& msg);
    void on_clear(SyncContext& ctx, core::PlayerId from, const core::MarkerClearMsg& msg);
    // Host: whether to take one from this player, and from where it could have been placed.
    bool host_takes(SyncContext& ctx, core::PlayerId from, const core::PlayerMarkerMsg& msg);
    void play_sound(RC::Unreal::UObject* pawn);

    const PuppetManager& m_puppets;
    core::MarkerBoard m_board;
    core::MarkerGate m_send_gate{core::MarkerGate::k_send_gap};
    core::MarkerGate m_host_gate{core::MarkerGate::k_host_gap};
    core::PlayerId m_local{core::k_no_player};
    std::vector<std::optional<core::PlayerMarkerMsg>> m_out; // nullopt takes this player's marker away
    bool m_wanted{};
    bool m_sound_due{};
    bool m_sound_failed{};
    RC::Unreal::FWeakObjectPtr m_sound;
    std::size_t m_placed{};
    std::size_t m_received{};
    std::size_t m_refused{};
};

} // namespace gsscoop::game
