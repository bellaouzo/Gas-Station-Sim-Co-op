#pragma once
// World & time rows (moving the clock forward) and Players rows (going to another player).
#include "core/tools/ClockJump.h"
#include "game/mirror/MirrorTargets.h"
#include "ToolSet.h"

namespace gsscoop::game
{

// AGSSGameState.TimeStruct, with the sky's clock when sky is given.
std::optional<core::GameTime> read_clock(RC::Unreal::UObject* game_state, RC::Unreal::UObject* sky);

class WorldTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override { m_singletons.clear(); }

    // "Day 13, 06:00", the clock Skip to morning goes to; empty when unknown
    std::string morning_text(const ToolContext& ctx);

  private:
    ToolResult move_clock(const ToolContext& ctx, std::int64_t minutes);
    ToolResult go_to(const ToolContext& ctx, core::PlayerId id);

    SingletonCache m_singletons;
};

} // namespace gsscoop::game
