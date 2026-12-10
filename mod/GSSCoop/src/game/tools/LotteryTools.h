#pragma once
// Lottery machine rows: unlock its section, sell a ticket, run the round's timer down. They act on the host's
// machine; LotteryShare carries the result to the clients.
#include "game/engine/CachedObject.h"
#include "ToolSet.h"

#include <string>

namespace gsscoop::game
{

class BuildingTools;

class LotteryTools final : public ToolSet
{
  public:
    explicit LotteryTools(BuildingTools& building) : m_building(building) {}

    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override;

  private:
    ToolResult unlock(const ToolContext& ctx);
    ToolResult sell_ticket(const ToolContext& ctx);
    ToolResult end_soon(const ToolContext& ctx);

    BuildingTools& m_building;
    CachedObject m_machine;
};

} // namespace gsscoop::game
