#include "BuildingTools.h"

#include "core/protocol/UnlockMessages.h"
#include "game/building/BuildingShare.h"
#include "game/building/MapUnlocks.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/quests/UnlockTags.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <iterator>
#include <optional>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/Engine/UDataTable.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FCamperStruct: EmployeeHomeLevelName at 0x28, as in MapPurchases.
constexpr std::size_t k_camper_map = 0x28;
const ArrayLayout k_campers{L"Campers", 0x40, {{L"EmployeeHomeLevelName", k_camper_map, 8}}};
const Prop<UObject*> k_cameras_table{L"DT_Cameras"};
const Prop<UObject*> k_campers_data{L"CampersData"};
const Prop<std::int32_t> k_max_level{L"MaxActorLevel"};

// The employee homes (campers) in GSSWorldSettings.CampersData, in its order.
std::vector<std::string> camper_maps(UObject* settings)
{
    std::vector<std::string> out;
    const RawArray* campers = k_campers.array(k_campers_data.object(settings));
    for (std::int32_t i = 0; campers && campers->data && i < campers->num && i < 64; ++i)
    {
        FName name;
        std::memcpy(&name, k_campers.entry(*campers, i) + k_camper_map, sizeof(name));
        if (std::string map = narrow(name.ToString()); map != "None")
        {
            out.push_back(std::move(map));
        }
    }
    return out;
}

struct UnlockRow
{
    const char* id;
    const char* name;
    const char* meta;
    core::UnlockSet (*tags)();
};

const UnlockRow k_unlock_rows[] = {
    {"unlock:carwash", "Unlock car wash", "Station, lever and pistol tags", &core::car_wash_unlocks},
    {"unlock:garage", "Unlock garage", "Builds the workshop; car lift and car parts tab tags", &core::garage_unlocks},
    {"unlock:employees", "Unlock employees (PC tab and hiring)", "Employees tab, caravan tag, first camper",
     &core::employee_unlocks},
    {"unlock:all", "Unlock all features", "Every feature and PC tab tag", &core::all_unlocks},
};

} // namespace

std::string BuildingTools::class_name(UObject* obj)
{
    UObject* cls = obj ? static_cast<UObject*>(obj->GetClassPrivate()) : nullptr;
    return cls ? narrow(cls->GetName()) : std::string();
}

std::optional<std::int32_t> BuildingTools::max_level(UObject* building)
{
    const auto read = k_max_level.get(building);
    if (!read)
    {
        return std::nullopt;
    }
    return core::building_top_level(class_name(building), *read);
}

void BuildingTools::forget()
{
    m_buildings.reset();
    m_raises.clear();
    m_maps.clear();
    m_maps_loaded = false;
    m_load.reset();
}

void BuildingTools::load_maps(const ToolContext& ctx)
{
    if (m_maps_loaded || !m_load.due(ctx.now))
    {
        return;
    }
    UObject* settings = m_buildings.singleton(L"GSSWorldSettings", ctx.now);
    UObject* table = k_cameras_table.object(settings);
    if (!table)
    {
        return;
    }
    std::vector<Map> found;
    for (const auto& pair : static_cast<UDataTable*>(table)->GetRowMap())
    {
        const std::string map = narrow(pair.Key.ToString());
        if (m_share.can_unlock_now(map, ctx.now))
        {
            found.push_back({map, false});
        }
    }
    for (const std::string& map : camper_maps(settings))
    {
        if (m_share.can_unlock_now(map, ctx.now))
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
    UObject* manager = m_buildings.singleton(L"ActionManagerSubsystem", ctx.now);
    for (const UnlockRow& u : k_unlock_rows)
    {
        auto row = tool_row(u.id, core::ToolCategory::Unlocks, "UN", u.name, u.meta, "Unlock");
        if (const auto locked = UnlockTags::still_locked(manager, u.tags()))
        {
            row.have = *locked == 0 ? std::string("unlocked") : std::format("{} tags locked", *locked);
        }
        out.push_back(std::move(row));
    }
    {
        const auto campers = camper_maps(m_buildings.singleton(L"GSSWorldSettings", ctx.now));
        const auto owned = MapUnlocks::unlocked(ctx.game_state);
        const auto have = std::count_if(campers.begin(), campers.end(), [&](const std::string& map) {
            return std::find(owned.begin(), owned.end(), map) != owned.end();
        });
        auto row = tool_row("camper:next", core::ToolCategory::Unlocks, "UN", "Buy another caravan (worker bed)",
                            "The next camper not owned, without the station level the game asks for", "Buy");
        row.have = std::format("{} of {} owned", have, campers.size());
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

ToolResult BuildingTools::unlock_tags(const ToolContext& ctx, std::string_view id)
{
    const auto it = std::find_if(std::begin(k_unlock_rows), std::end(k_unlock_rows),
                                 [&](const UnlockRow& u) { return id == u.id; });
    if (it == std::end(k_unlock_rows))
    {
        return failed("unknown unlock row");
    }
    UObject* manager = m_buildings.singleton(L"ActionManagerSubsystem", ctx.now);
    if (!manager)
    {
        return failed("no ActionManagerSubsystem here");
    }
    const auto tags = UnlockTags::unlock(manager, it->tags());
    std::string text = std::format("{}: {} tags set{}", it->name, tags.changed,
                                   tags.failed ? std::format(", {} failed", tags.failed) : std::string());
    if (id == "unlock:employees")
    {
        text += first_camper(ctx);
    }
    if (id == "unlock:carwash" || id == "unlock:all")
    {
        text += raise_to(ctx, "CarWash", "car wash", 1);
    }
    if (id == "unlock:garage" || id == "unlock:all")
    {
        text += raise_to(ctx, "Garage", "garage", 1);
    }
    return tags.failed == 0 ? done(text) : failed(text);
}

std::string BuildingTools::first_camper(const ToolContext& ctx)
{
    const auto campers = camper_maps(m_buildings.singleton(L"GSSWorldSettings", ctx.now));
    const auto owned = MapUnlocks::unlocked(ctx.game_state);
    if (campers.empty())
    {
        return "; no camper list found";
    }
    for (const auto& map : campers)
    {
        if (std::find(owned.begin(), owned.end(), map) != owned.end())
        {
            return "; a camper is already owned";
        }
    }
    const std::string why = m_share.unlock_for_host_tools(campers.front(), ctx.now);
    m_maps_loaded = false;
    return why.empty() ? "; bought camper " + core::pretty_name(campers.front()) : "; camper not bought: " + why;
}

// Each camper is a bed for one more worker. The game asks for a station level first; this doesn't.
ToolResult BuildingTools::next_camper(const ToolContext& ctx)
{
    const auto campers = camper_maps(m_buildings.singleton(L"GSSWorldSettings", ctx.now));
    const auto owned = MapUnlocks::unlocked(ctx.game_state);
    for (const auto& map : campers)
    {
        if (std::find(owned.begin(), owned.end(), map) == owned.end())
        {
            const std::string why = m_share.unlock_for_host_tools(map, ctx.now);
            m_maps_loaded = false;
            return why.empty() ? done("Bought camper " + core::pretty_name(map)) : failed(why);
        }
    }
    return failed(campers.empty() ? "no camper list found" : "every camper is owned");
}

std::vector<std::string> BuildingTools::map_names(const ToolContext& ctx)
{
    load_maps(ctx);
    std::vector<std::string> names;
    for (const auto& map : m_maps)
    {
        names.push_back(map.name);
    }
    return names;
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
    if (id == "camper:next")
    {
        return next_camper(ctx);
    }
    if (id.starts_with("unlock:"))
    {
        return unlock_tags(ctx, id);
    }
    if (id.starts_with("map:"))
    {
        return unlock(ctx, std::string(id.substr(4)));
    }
    return std::nullopt;
}

} // namespace gsscoop::game
