#pragma once
// The pump tip popup (FuelStation_Bp_C:OnExtraMoney), shown on every player's screen, not only on the one
// whose fill earned it (docs/systems/satisfaction.md). Only the popup; the tip's money and stat are sent
// elsewhere. Game thread only.
#include "core/protocol/FuelMessages.h"
#include "core/sync/FuelTipSync.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <string>

namespace gsscoop::game
{

class HookCall;

class FuelTips final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now) override;
    void tick(SyncContext& ctx) override;
    std::string dump() const override;

  private:
    void on_tip(HookCall& call);
    void on_message(SyncContext& ctx, core::PlayerId from, const core::FuelTipMsg& msg);
    bool show(const core::FuelTipMsg& tip);

    EntityRegistry* m_entities{};
    core::TipQueue m_queue;
    std::size_t m_sent{};
    std::size_t m_shown{};
    bool m_logged_no_id{};
    bool m_logged_failure{};
};

} // namespace gsscoop::game
