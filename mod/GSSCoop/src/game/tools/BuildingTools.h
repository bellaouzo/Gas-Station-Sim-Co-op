#pragma once
// Upgrades rows (building levels) and Unlocks rows (feature tags, decorations, sectors and campers).
#include "core/Every.h"
#include "game/building/Buildings.h"
#include "ToolSet.h"

#include <cstdint>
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
    std::vector<ToolResult> later(const ToolContext& ctx) override;
    void forget() override;

    // The sectors, decorations and campers the Unlocks rows list.
    std::vector<std::string> map_names(const ToolContext& ctx);
    ToolResult unlock(const ToolContext& ctx, const std::string& map);
    // Raises the first building whose class name holds class_part to level (or its top), one level at a time.
    // Text for a result line: empty if it is already there.
    std::string raise_to(const ToolContext& ctx, const char* class_part, const char* title, std::int32_t level);
    // The level of that building; nullopt if there is none or it can't be read.
    std::optional<std::int32_t> level_of(const ToolContext& ctx, const char* class_part);

  private:
    struct Map
    {
        std::string name;
        bool camper{};
    };

    // A building being taken up level by level. Each step is the game's own single-level upgrade, which is
    // what buys the level's maps and streams its sublevels in; a jump through the save-load path doesn't.
    struct Raise
    {
        std::string building; // the actor's name
        std::string title;
        std::string class_name;
        std::int32_t from{};
        std::int32_t next{};
        std::int32_t target{};
        std::int32_t top{};
        std::size_t maps_before{};
        bool settling{}; // all steps done; waiting for the last maps to arrive
        double at{};
    };

    static std::string class_name(RC::Unreal::UObject* obj);
    // The building's top level; nullopt if it can't be read.
    static std::optional<std::int32_t> max_level(RC::Unreal::UObject* building);
    void load_maps(const ToolContext& ctx);
    ToolResult start_raise(const ToolContext& ctx, RC::Unreal::UObject* building, std::int32_t level,
                           std::int32_t target, std::int32_t top);
    // Runs the next level of the raise; false if the game wouldn't.
    bool step(const ToolContext& ctx, Raise& raise);
    ToolResult level_up(const ToolContext& ctx, const std::string& name, core::GiveAmount amount);
    ToolResult unlock_tags(const ToolContext& ctx, std::string_view id);
    // Buys the first employee camper if none is owned; text for the result line.
    std::string first_camper(const ToolContext& ctx);
    ToolResult next_camper(const ToolContext& ctx);

    BuildingShare& m_share;
    Buildings m_buildings;
    std::vector<Map> m_maps;
    std::vector<Raise> m_raises;
    bool m_maps_loaded{};
    core::Every m_load{5.0};
};

} // namespace gsscoop::game
