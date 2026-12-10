#include "LotteryTools.h"

#include "BuildingTools.h"
#include "core/tools/ToolRows.h"
#include "game/building/MapUnlocks.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/shop/LotteryMachine.h"

#include <algorithm>
#include <cctype>
#include <format>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr int k_end_seconds = 5;

bool names_lottery(const std::string& map)
{
    std::string lower = map;
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.find("lotter") != std::string::npos;
}

} // namespace

void LotteryTools::forget()
{
    m_machine.reset();
}

void LotteryTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    UObject* machine = m_machine.get(ctx.now, [] { return lottery_machine(); });
    const auto state = machine ? read_lottery(machine) : std::nullopt;
    const std::string have = state ? lottery_text(*state) : "no machine here";

    auto row = tool_row("lottery:unlock", ToolCategory::Unlocks, "LO", "Unlock the lottery machine",
                        "Buys the section the lottery machine stands in, as its Unlocks row does", "Unlock");
    row.have = have;
    out.push_back(row);
    row = tool_row("lottery:ticket", ToolCategory::Customers, "LO", "Sell a lottery ticket",
                   "One ticket sale on the running round (LotteryMachine:BuyTicket), as a customer buys it", "Sell");
    row.have = have;
    out.push_back(row);
    row = tool_row("lottery:end", ToolCategory::Customers, "LO", "Lottery round ends in 5 seconds",
                   "Sets the running round's timer to 5 seconds", "Set");
    row.have = have;
    out.push_back(row);
}

ToolResult LotteryTools::unlock(const ToolContext& ctx)
{
    UObject* machine = m_machine.get(ctx.now, [] { return lottery_machine(); });
    std::string map = machine ? lottery_map(machine) : std::string();
    const auto maps = m_building.map_names(ctx);
    if (map.empty() || map == "None")
    {
        const auto found = std::ranges::find_if(maps, names_lottery);
        if (found == maps.end())
        {
            std::string all;
            for (const auto& name : maps)
            {
                all += (all.empty() ? "" : ", ") + name;
            }
            log_info("tools", "unlockable maps: " + all);
            return failed(machine ? "the lottery machine names no section"
                                  : "no lottery machine here and no unlockable map names one; the maps are in "
                                    "UE4SS.log");
        }
        map = *found;
    }
    const auto owned = MapUnlocks::unlocked(ctx.game_state);
    if (std::ranges::find(owned, map) != owned.end())
    {
        return failed(std::format("the lottery machine's section {} is already owned", core::pretty_name(map)));
    }
    return m_building.unlock(ctx, map);
}

ToolResult LotteryTools::sell_ticket(const ToolContext& ctx)
{
    UObject* machine = m_machine.get(ctx.now, [] { return lottery_machine(); });
    const auto before = machine ? read_lottery(machine) : std::nullopt;
    if (!before)
    {
        return failed("no lottery machine here");
    }
    if (before->state != core::k_lottery_running)
    {
        return failed("no round is running; start one on the machine's screen first");
    }
    if (!FunctionCall(machine, STR("BuyTicket")).invoke())
    {
        return failed("LotteryMachine:BuyTicket failed");
    }
    const auto after = read_lottery(machine);
    return done(std::format("Sold a lottery ticket; earnings {:.2f} to {:.2f}", before->earnings,
                            after ? after->earnings : before->earnings));
}

ToolResult LotteryTools::end_soon(const ToolContext& ctx)
{
    UObject* machine = m_machine.get(ctx.now, [] { return lottery_machine(); });
    const auto state = machine ? read_lottery(machine) : std::nullopt;
    if (!state)
    {
        return failed("no lottery machine here");
    }
    if (state->state != core::k_lottery_running)
    {
        return failed("no round is running");
    }
    return set_lottery_seconds(machine, k_end_seconds)
               ? done(std::format("The lottery round ends in {} seconds", k_end_seconds))
               : failed("the round's timer isn't writable");
}

std::optional<ToolResult> LotteryTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    (void)amount;
    if (id == "lottery:unlock")
    {
        return unlock(ctx);
    }
    if (id == "lottery:ticket")
    {
        return sell_ticket(ctx);
    }
    if (id == "lottery:end")
    {
        return end_soon(ctx);
    }
    return std::nullopt;
}

} // namespace gsscoop::game
