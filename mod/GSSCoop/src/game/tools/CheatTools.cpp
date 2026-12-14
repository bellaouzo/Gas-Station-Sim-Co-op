#include "CheatTools.h"

#include "core/tools/ToolPresets.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr int k_most_objectives = 50;

struct TaskKind
{
    const char* id;
    const char* name;
    const char* meta;
    std::uint8_t type; // ECustomerType
    const char* what;
};

constexpr TaskKind k_task_kinds[] = {
    {"cheat:scuba", "Scuba customer", "Needs the diving building, maps that have one", 5, "scuba customer"},
    {"cheat:windsurf", "Windsurfing customer", "Needs the windsurf rental, maps that have one", 6,
     "windsurfing customer"},
    {"cheat:party", "Party customer", "Needs the party spot, maps that have one", 7, "party customer"},
    {"cheat:bar", "Bar customer", "Needs the bar, maps that have one", 10, "bar customer"},
};

const Prop<std::int32_t> k_car_limit{L"MaxVehiclesOnMap"}; // UAIManager

UObject* ai_manager(const ToolContext& ctx)
{
    return field_object(ctx.game_state, L"AIManager");
}

std::optional<int> read_limit(const ToolContext& ctx)
{
    const auto limit = k_car_limit.get(ai_manager(ctx));
    return limit ? std::optional<int>(*limit) : std::nullopt;
}

} // namespace

void CheatTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    out.push_back(tool_row("cheat:skipobj", ToolCategory::Customers, "QU", "Skip objectives",
                           "The current quest's objectives, up to 50 at once", "Skip", true));
    const auto limit = read_limit(ctx);
    const std::string have = limit ? std::format("limit {}", *limit) : std::string();
    auto row = tool_row("cheat:carsup", ToolCategory::Customers, "CU", "Raise car limit",
                        "Customer cars allowed on the map at once; Max adds 50", "Raise", true);
    row.have = have;
    out.push_back(row);
    row = tool_row("cheat:carsdown", ToolCategory::Customers, "CU", "Lower car limit",
                   "Fewer customer cars at once, never below 1", "Lower", true);
    row.have = have;
    out.push_back(row);
    for (const auto& kind : k_task_kinds)
    {
        out.push_back(tool_row(kind.id, ToolCategory::Customers, "CU", kind.name, kind.meta, "Spawn"));
    }
    out.push_back(tool_row("cheat:gateoff", ToolCategory::Unlocks, "UN", "Upgrades ignore quests (tech tree)",
                           "PC tech tree upgrades no longer wait for quest progress; they still cost money", "Allow"));
    out.push_back(tool_row("cheat:gateon", ToolCategory::Unlocks, "UN", "Upgrades follow quests again",
                           "Upgrades wait for their quest, as normal", "Restore"));
}

ToolResult CheatTools::skip_objectives(const ToolContext& ctx, core::GiveAmount amount)
{
    const int count = static_cast<int>(core::amount_count(amount, k_most_objectives));
    FunctionCall call(ctx.controller, STR("Cheat_SkipObjectives"));
    if (!call.set<std::int32_t>("NumberOfObjectivesToSkip", count) || !call.invoke())
    {
        return failed("GSSPlayerController:Cheat_SkipObjectives failed");
    }
    return done(std::format("Skipped {} quest objective{}", count, count == 1 ? "" : "s"));
}

ToolResult CheatTools::car_limit(const ToolContext& ctx, core::GiveAmount amount, bool raise)
{
    const auto before = read_limit(ctx);
    if (!before)
    {
        return failed("AIManager.MaxVehiclesOnMap isn't readable");
    }
    const int target = core::vehicle_limit(*before, amount, raise);
    FunctionCall call(ctx.controller, STR("Cheat_SetMaxAmountOfVehicles"));
    if (!call.set<float>("Amount", static_cast<float>(target)) || !call.invoke())
    {
        return failed("GSSPlayerController:Cheat_SetMaxAmountOfVehicles failed");
    }
    const auto after = read_limit(ctx);
    return done(std::format("Customer car limit {} to {} (was {}, now reads {})", raise ? "raised" : "lowered", target,
                            *before, after ? std::to_string(*after) : "unreadable"));
}

ToolResult CheatTools::task_customer(const ToolContext& ctx, std::uint8_t type, const char* what)
{
    FunctionCall call(ctx.controller, STR("Cheat_SpawnTaskCustomer"));
    if (!call.set<std::uint8_t>("TaskForCustomer", type) || !call.invoke())
    {
        return failed("GSSPlayerController:Cheat_SpawnTaskCustomer failed");
    }
    return done(std::format("Asked for a {}; nothing comes if this map has no matching building", what));
}

ToolResult CheatTools::quest_gate(const ToolContext& ctx, bool ignore)
{
    FunctionCall call(ctx.controller, STR("Cheat_IgnoreQuestProgressForUpgrades"));
    if (!call.set<bool>("bIgnore", ignore) || !call.invoke())
    {
        return failed("GSSPlayerController:Cheat_IgnoreQuestProgressForUpgrades failed");
    }
    return done(ignore ? "Upgrades now ignore quest progress" : "Upgrades follow quest progress again");
}

std::optional<ToolResult> CheatTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    if (id == "cheat:skipobj")
    {
        return skip_objectives(ctx, amount);
    }
    if (id == "cheat:carsup")
    {
        return car_limit(ctx, amount, true);
    }
    if (id == "cheat:carsdown")
    {
        return car_limit(ctx, amount, false);
    }
    for (const auto& kind : k_task_kinds)
    {
        if (id == kind.id)
        {
            return task_customer(ctx, kind.type, kind.what);
        }
    }
    if (id == "cheat:gateoff")
    {
        return quest_gate(ctx, true);
    }
    if (id == "cheat:gateon")
    {
        return quest_gate(ctx, false);
    }
    return std::nullopt;
}

} // namespace gsscoop::game
