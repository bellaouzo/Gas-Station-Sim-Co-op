#include "BuildingTools.h"

#include "game/building/BuildingShare.h"
#include "game/building/MapUnlocks.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <Unreal/Engine/UDataTable.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FCamperStruct: EmployeeHomeLevelName at 0x28, as in MapPurchases.
constexpr std::size_t k_camper_stride = 0x40;
constexpr std::size_t k_camper_map = 0x28;
constexpr double k_load_retry = 5.0;

std::optional<std::int32_t> max_level(UObject* building)
{
    const auto* p = building ? building->GetValuePtrByPropertyNameInChain<std::int32_t>(STR("MaxActorLevel")) : nullptr;
    return p ? std::optional<std::int32_t>(*p) : std::nullopt;
}

std::string class_name(UObject* obj)
{
    UObject* cls = obj ? static_cast<UObject*>(obj->GetClassPrivate()) : nullptr;
    return cls ? narrow(cls->GetName()) : std::string();
}

} // namespace

void BuildingTools::forget()
{
    m_buildings.reset();
    m_maps.clear();
    m_maps_loaded = false;
    m_next_load = 0;
}

void BuildingTools::load_maps(const ToolContext& ctx)
{
    if (m_maps_loaded || ctx.now < m_next_load)
    {
        return;
    }
    m_next_load = ctx.now + k_load_retry;
    UObject* settings = m_buildings.singleton(L"GSSWorldSettings", ctx.now);
    auto** table = settings ? settings->GetValuePtrByPropertyNameInChain<UObject*>(STR("DT_Cameras")) : nullptr;
    if (!table || !*table)
    {
        return;
    }
    std::vector<Map> found;
    for (const auto& pair : static_cast<UDataTable*>(*table)->GetRowMap())
    {
        const std::string map = narrow(pair.Key.ToString());
        if (m_share.can_unlock_now(map, ctx.now))
        {
            found.push_back({map, false});
        }
    }
    auto** data = settings->GetValuePtrByPropertyNameInChain<UObject*>(STR("CampersData"));
    const auto* campers = data && *data ? (*data)->GetValuePtrByPropertyNameInChain<RawArray>(STR("Campers")) : nullptr;
    for (std::int32_t i = 0; campers && campers->data && i < campers->num && i < 64; ++i)
    {
        FName name;
        std::memcpy(&name, campers->data + static_cast<std::size_t>(i) * k_camper_stride + k_camper_map, sizeof(name));
        const std::string map = narrow(name.ToString());
        if (map != "None" && m_share.can_unlock_now(map, ctx.now))
        {
            found.push_back({map, true});
        }
    }
    m_maps = std::move(found);
    m_maps_loaded = true;
    log_info("tools", std::format("{} unlockable maps found", m_maps.size()));
}

void BuildingTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    for (UObject* building : m_buildings.all(ctx.now))
    {
        const auto level = Buildings::level(building);
        const auto top = max_level(building);
        if (!level || !top || *top <= 0)
        {
            continue;
        }
        auto row = tool_row("building:" + narrow(building->GetName()), core::ToolCategory::Upgrades, "UP",
                            core::pretty_name(class_name(building)), "Building level",
                            *level > 0 ? "Level up" : "Build", true);
        row.have = *level > 0 ? std::format("level {} of {}", *level, *top) : std::string("not built");
        out.push_back(std::move(row));
    }
    load_maps(ctx);
    const auto owned = MapUnlocks::unlocked(ctx.game_state);
    for (const auto& map : m_maps)
    {
        auto row = tool_row("map:" + map.name, core::ToolCategory::Unlocks, "UN", core::pretty_name(map.name),
                            map.camper ? "Camper" : "Decoration or sector", "Unlock");
        row.have = std::find(owned.begin(), owned.end(), map.name) != owned.end() ? "owned" : "locked";
        out.push_back(std::move(row));
    }
}

ToolResult BuildingTools::level_up(const ToolContext& ctx, const std::string& name, core::GiveAmount amount)
{
    for (UObject* building : m_buildings.all(ctx.now))
    {
        if (narrow(building->GetName()) != name)
        {
            continue;
        }
        const auto level = Buildings::level(building);
        const auto top = max_level(building);
        if (!level || !top)
        {
            return failed("the building level isn't readable");
        }
        const auto target = core::raised_level(amount, *level, *top);
        if (target == *level)
        {
            return failed("already at the top level");
        }
        // One level plays the game's own upgrade with its cutscene; a jump takes the save-load path.
        if (!Buildings::set_level(building, target, target - *level > 1))
        {
            return failed("SetActorLevel failed");
        }
        return done(std::format("{} raised to level {} of {}", core::pretty_name(class_name(building)), target, *top));
    }
    return failed("that building isn't here any more");
}

ToolResult BuildingTools::unlock(const ToolContext& ctx, const std::string& map)
{
    const auto owned = MapUnlocks::unlocked(ctx.game_state);
    if (std::find(owned.begin(), owned.end(), map) != owned.end())
    {
        return failed(core::pretty_name(map) + " is already owned");
    }
    const std::string why = m_share.unlock_for_host_tools(map, ctx.now);
    return why.empty() ? done("Unlocked " + core::pretty_name(map)) : failed(why);
}

std::optional<ToolResult> BuildingTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    if (id.starts_with("building:"))
    {
        return level_up(ctx, std::string(id.substr(9)), amount);
    }
    if (id.starts_with("map:"))
    {
        return unlock(ctx, std::string(id.substr(4)));
    }
    return std::nullopt;
}

} // namespace gsscoop::game
