#pragma once
// Worker rows: hire one on the current shift through the PC's hire card, and leave every worker owed a wage.
// The host's roster sync (WorkerShare, WorkerPlans) carries both to the clients.
#include "ToolSet.h"

#include <cstdint>
#include <string>

namespace gsscoop::game
{

class WorkerTools final : public ToolSet
{
  public:
    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;

  private:
    ToolResult hire(const ToolContext& ctx);
    // Gives the new worker its job and the current shift; text for the result line.
    std::string set_up(RC::Unreal::UObject* shift, std::size_t hired);
    ToolResult owe_wages();
};

} // namespace gsscoop::game
