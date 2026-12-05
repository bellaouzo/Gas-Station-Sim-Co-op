#include "BuildingTools.h"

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
constexpr std::size_t k_camper_map = 0x28;
const ArrayLayout k_campers{L"Campers", 0x40, {{L"EmployeeHomeLevelName", k_camper_map, 8}}};
const Prop<UObject*> k_cameras_table{L"DT_Cameras"};
const Prop<UObject*> k_campers_data{L"CampersData"};
const Prop<std::int32_t> k_max_level{L"MaxActorLevel"};
constexpr double k_load_retry = 5.0;

std::optional<std::int32_t> max_level(UObject* building)
{
    return k_max_level.get(building);
}

std::string class_name(UObject* obj)
{
    UObject* cls = obj ? static_cast<UObject*>(obj->GetClassPrivate()) : nullptr;
    return cls ? narrow(cls->GetName()) : std::string();
}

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
    {"unlock:employees", "Unlock employees (PC tab and hiring)", "Employees tab, caravan tag, first camper",
     &core::employee_unlocks},
    {"unlock:all", "Unlock all features", "Every feature and PC tab tag", &core::all_unlocks},
};

// How many of the set's tags aren't unlocked here; nullopt if the tags can't be read.
std::optional<std::size_t> still_locked(UObject* manager, const core::UnlockSet& set)
{
    const auto now = UnlockTags::read(manager);
    if (!now)
    {
        return std::nullopt;
    }
    std::size_t locked = 0;
    for (const auto& tag : set.gameplay)
    {
        locked += std::find(now->gameplay.begin(), now->gameplay.end(), core::UnlockTag{tag, core::k_stuff_unlocked}) ==
                  now->gameplay.end();
    }
    for (const auto& tag : set.ui)
    {
        locked += std::find(now->ui.begin(), now->ui.end(), core::UnlockTag{tag, core::k_ui_unlocked}) == now->ui.end();
    }
    return locked;
}

std::string unlock_text(const UnlockTags::Applied& tags)
{
    if (tags.changed == 0 && tags.failed == 0)
    {
        return {};
    }
    return std::format("; {} unlock tags set{}", tags.changed,
                       tags.failed ? std::format(", {} failed", tags.failed) : std::string());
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
        if (const auto locked = still_locked(manager, u.tags()))
        {
            row.have = *locked == 0 ? std::string("unlocked") : std::format("{} tags locked", *locked);
        }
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
        const auto set = core::building_unlocks(class_name(building), target);
        const auto tags = UnlockTags::unlock(m_buildings.singleton(L"ActionManagerSubsystem", ctx.now), set);
        return done(std::format("{} raised to level {} of {}{}", core::pretty_name(class_name(building)), target, *top,
                                unlock_text(tags)));
    }
    return failed("that building isn't here any more");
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
