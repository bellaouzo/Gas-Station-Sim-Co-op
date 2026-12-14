#pragma once
// Tool rows (hammer, airbrush): put the tool in the host's own inventory, as buying it in the PC Tools tab
// does. Tools are per player, so a client still buys its own.
#include "ToolSet.h"

namespace gsscoop::game
{

class KeyItemTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;

    struct Tool;

  private:
    ToolResult give(const ToolContext& ctx, const Tool& tool);
};

} // namespace gsscoop::game
