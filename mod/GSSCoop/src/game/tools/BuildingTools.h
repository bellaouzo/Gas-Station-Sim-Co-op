#pragma once
// Upgrades rows (building levels) and Unlocks rows (decorations, sectors and campers).
#include "game/building/Buildings.h"
#include "ToolSet.h"

#include <string>
#include <vector>

namespace gsscoop::game
{

class BuildingShare;

class BuildingTools final : public ToolSet
{
  public:
    explicit BuildingTools(BuildingShare& share) : m_share(share) {}

    void rows(const ToolContext& ctx, std::vector<core::ToolRow>& out) override;
    std::optional<ToolResult> run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount) override;
    void forget() override;

  private:
    struct Map
    {
        std::string name;
        bool camper{};
    };

    void load_maps(const ToolContext& ctx);
    ToolResult level_up(const ToolContext& ctx, const std::string& name, core::GiveAmount amount);
    ToolResult unlock(const ToolContext& ctx, const std::string& map);

    BuildingShare& m_share;
    Buildings m_buildings;
    std::vector<Map> m_maps;
    bool m_maps_loaded{};
    double m_next_load{};
};

} // namespace gsscoop::game
