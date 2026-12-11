#pragma once
// Timed challenge rows: start one now, complete it, run its timer out. They act on the host's challenge
// manager; ChallengeShare carries the result to the clients.
#include "ToolSet.h"

namespace gsscoop::game
{

class ChallengeTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;

  private:
    ToolResult start_now(const ToolContext& ctx);
    ToolResult complete(const ToolContext& ctx);
    ToolResult run_out(const ToolContext& ctx);
};

} // namespace gsscoop::game
