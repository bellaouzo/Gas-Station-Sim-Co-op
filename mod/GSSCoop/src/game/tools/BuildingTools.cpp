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
// Between levels, long enough for the last one's maps to start streaming; and for the last maps to arrive.
constexpr double k_step_gap = 3.0;
constexpr double k_settle = 2.5;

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
    {"unlock:garage", "Unlock garage", "Builds the workshop; car lift and car parts tab tags", &core::garage_unlocks},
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
    m_raises.clear();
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
        return start_raise(ctx, building, *level, target, *top);
    }
    return failed("that building isn't here any more");
}

ToolResult BuildingTools::start_raise(const ToolContext& ctx, UObject* building, std::int32_t level,
                                      std::int32_t target, std::int32_t top)
{
    const std::string name = narrow(building->GetName());
    for (const Raise& r : m_raises)
    {
        if (r.building == name)
        {
            return failed("it is already being raised");
        }
    }
    Raise raise;
    raise.building = name;
    raise.class_name = class_name(building);
    raise.title = core::pretty_name(raise.class_name);
    raise.from = level;
    raise.next = level + 1;
    raise.target = target;
    raise.top = top;
    raise.maps_before = MapUnlocks::unlocked(ctx.game_state).size();
    if (!step(ctx, raise))
    {
        return failed("SetActorLevel failed");
    }
    const std::int32_t steps = target - level;
    std::string text = std::format("Raising {} to level {} of {}", raise.title, target, top);
    if (steps > 1)
    {
        text += std::format(" one level at a time ({} steps)", steps);
    }
    m_raises.push_back(std::move(raise));
    return done(text);
}

bool BuildingTools::step(const ToolContext& ctx, Raise& raise)
{
    UObject* building = nullptr;
    for (UObject* b : m_buildings.all(ctx.now))
    {
        if (narrow(b->GetName()) == raise.building)
        {
            building = b;
        }
    }
    if (!building || !Buildings::set_level(building, raise.next, false))
    {
        return false;
    }
    const auto tags = UnlockTags::unlock(m_buildings.singleton(L"ActionManagerSubsystem", ctx.now),
                                         core::building_unlocks(raise.class_name, raise.next));
    log_info("tools", std::format("{} is now level {}{}", raise.title, raise.next, unlock_text(tags)));
    ++raise.next;
    raise.settling = raise.next > raise.target;
    raise.at = ctx.now + (raise.settling ? k_settle : k_step_gap);
    return true;
}

std::vector<ToolResult> BuildingTools::later(const ToolContext& ctx)
{
    std::vector<ToolResult> out;
    for (auto it = m_raises.begin(); it != m_raises.end();)
    {
        if (ctx.now < it->at)
        {
            ++it;
            continue;
        }
        if (!it->settling)
        {
            if (!step(ctx, *it))
            {
                out.push_back(failed(std::format("{} stopped at level {} of {}: SetActorLevel failed for level {}",
                                                 it->title, it->next - 1, it->top, it->next)));
                it = m_raises.erase(it);
                continue;
            }
            ++it;
            continue;
        }
        const std::size_t now_owned = MapUnlocks::unlocked(ctx.game_state).size();
        const std::size_t maps = now_owned > it->maps_before ? now_owned - it->maps_before : 0;
        const auto outcome = core::raise_outcome(it->title, it->from, it->target, it->top, maps);
        out.push_back(outcome.ok ? done(outcome.text) : failed(outcome.text));
        it = m_raises.erase(it);
    }
    return out;
}

std::string BuildingTools::build_first_level(const ToolContext& ctx, const char* class_part, const char* title)
{
    for (UObject* building : m_buildings.all(ctx.now))
    {
        if (class_name(building).find(class_part) == std::string::npos)
        {
            continue;
        }
        const auto level = Buildings::level(building);
        const auto top = max_level(building);
        if (!level || !top)
        {
            return std::format("; the {} level isn't readable", title);
        }
        if (*level > 0)
        {
            return {};
        }
        const auto started = start_raise(ctx, building, 0, 1, *top);
        return started.ok ? std::format("; building the {} (level 1)", title)
                          : std::format("; the {} wasn't built: {}", title, started.text);
    }
    return std::format("; no {} building found", title);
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
        text += build_first_level(ctx, "CarWash", "car wash");
    }
    if (id == "unlock:garage" || id == "unlock:all")
    {
        text += build_first_level(ctx, "Garage", "garage");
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
