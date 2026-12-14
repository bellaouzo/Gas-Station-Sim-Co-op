#pragma once
// Unlocks rows that open one feature the way its quest would: the PC Services cards, the sewer, the automatic
// car wash and Rudy, plus a dune to dig and a jump to the pump room. Tags reach clients through UnlockShare,
// building levels through BuildingShare and the sewer doors through ToggleShare.
#include "core/tools/UnlockPresets.h"
#include "game/engine/CachedObject.h"
#include "ToolSet.h"

#include <cstdint>
#include <optional>
#include <string>

namespace gsscoop::game
{

class BuildingTools;

class FeatureTools final : public ToolSet
{
  public:
    explicit FeatureTools(BuildingTools& building) : m_building(building) {}

    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override { m_singletons.clear(); }

    struct Card;

  private:
    RC::Unreal::UObject* manager(const ToolContext& ctx);
    std::string locked_text(const ToolContext& ctx, const core::UnlockSet& set);
    void unlock_rows(const ToolContext& ctx, std::vector<core::ToolRow>& out);
    void world_rows(const ToolContext& ctx, std::vector<core::ToolRow>& out);
    ToolResult services(const ToolContext& ctx, const Card& card);
    ToolResult sewer(const ToolContext& ctx);
    ToolResult automatic_wash(const ToolContext& ctx);
    ToolResult digger(const ToolContext& ctx);
    ToolResult dune(const ToolContext& ctx);
    ToolResult pump_room(const ToolContext& ctx);

    BuildingTools& m_building;
    SingletonCache m_singletons;
};

} // namespace gsscoop::game
