#pragma once
// Rows that call the game's own Cheat_* functions on the host's player controller: skipping quest
// objectives, the customer car limit, map-specific task customers and the quest gate on upgrades.
// The host's game does the work; quests, customers and unlocks reach the clients through their syncs.
#include "ToolSet.h"

namespace gsscoop::game
{

class CheatTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;

  private:
    ToolResult skip_objectives(const ToolContext& ctx, core::GiveAmount amount);
    ToolResult car_limit(const ToolContext& ctx, core::GiveAmount amount, bool raise);
    ToolResult task_customer(const ToolContext& ctx, std::uint8_t type, const char* what);
    ToolResult quest_gate(const ToolContext& ctx, bool ignore);
};

} // namespace gsscoop::game
