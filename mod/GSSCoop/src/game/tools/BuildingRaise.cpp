// BuildingTools: taking a building up level by level.
#include "BuildingTools.h"
#include "core/tools/ToolLog.h"
#include "core/tools/UnlockPresets.h"
#include "game/building/MapUnlocks.h"
#include "game/engine/Log.h"
#include "game/quests/UnlockTags.h"

#include <algorithm>
#include <format>
#include <optional>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// Between levels, long enough for the last one's maps to start streaming; and for the last maps to arrive.
constexpr double k_step_gap = 3.0;
constexpr double k_settle = 2.5;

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

std::optional<std::int32_t> BuildingTools::level_of(const ToolContext& ctx, const char* class_part)
{
    for (UObject* building : m_buildings.all(ctx.now))
    {
        if (class_name(building).find(class_part) != std::string::npos)
        {
            return Buildings::level(building);
        }
    }
    return std::nullopt;
}

std::string BuildingTools::raise_to(const ToolContext& ctx, const char* class_part, const char* title,
                                    std::int32_t level)
{
    for (UObject* building : m_buildings.all(ctx.now))
    {
        if (class_name(building).find(class_part) == std::string::npos)
        {
            continue;
        }
        const auto now = Buildings::level(building);
        const auto top = max_level(building);
        if (!now || !top)
        {
            return std::format("; the {} level isn't readable", title);
        }
        const std::int32_t target = std::min(level, *top);
        if (*now >= target)
        {
            return {};
        }
        const auto started = start_raise(ctx, building, *now, target, *top);
        return started.ok ? std::format("; raising the {} to level {}", title, target)
                          : std::format("; the {} wasn't raised: {}", title, started.text);
    }
    return std::format("; no {} building found", title);
}

} // namespace gsscoop::game
