#include "EconomyTools.h"

#include "core/tools/ToolPresets.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_money_step = 1000.0;
constexpr double k_money_most = 1000000.0;
constexpr double k_quick_money = 10000.0;
constexpr float k_fuel_step = 100.f;
// ERenown_Reasons::CHEATS
constexpr std::uint8_t k_renown_cheats = 12;

std::string dollars(double amount)
{
    return "$" + core::grouped(amount);
}

// URenownLevelingType and its URenownType
const Prop<std::int32_t> k_renown_level{L"RenownLevel"};
const Prop<std::int32_t> k_renown_cap{L"RenownLevelCap"};
const Prop<std::int32_t> k_progress_upper{L"RenownProgressUpperCap"};
const Prop<std::int32_t> k_progress_lower{L"RenownProgressLowerCap"};

} // namespace

void EconomyTools::forget()
{
    m_tank.forget();
    m_singletons.clear();
}

std::optional<EconomyTools::Popularity> EconomyTools::popularity(double now)
{
    UObject* renown = field_object(m_singletons.find(L"RenownSubsystem", now), L"RenownPopularity");
    const auto level = k_renown_level.get(renown);
    const auto cap = k_renown_cap.get(renown);
    const auto upper = k_progress_upper.get(renown);
    const auto lower = k_progress_lower.get(renown);
    if (!level || !cap)
    {
        return std::nullopt;
    }
    return Popularity{*level, *cap, upper && lower ? std::max(*upper - *lower, 1) : 100};
}

void EconomyTools::rows(const ToolContext& ctx, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    const auto money = m_wallet.read(ctx.now);
    const std::string balance = money ? "$ " + core::grouped(*money) : std::string();
    auto row = tool_row("money:10k", ToolCategory::Money, "$", "+ $10,000", "Shared wallet", "Add");
    row.have = balance;
    out.push_back(row);
    row = tool_row("money:add", ToolCategory::Money, "$", "Money", "Shared wallet, $1,000 per step", "Add", true);
    row.have = balance;
    out.push_back(row);
    row = tool_row("money:remove", ToolCategory::Money, "$", "Remove money", "Shared wallet, $1,000 per step", "Remove",
                   true);
    row.have = balance;
    out.push_back(row);

    if (const auto pop = popularity(ctx.now))
    {
        const std::string have = std::format("level {} of {}", pop->level, pop->cap);
        row = tool_row("pop:add", ToolCategory::Money, "PO", "Popularity", "Level and progress, x10 is about one level",
                       "Add", true);
        row.have = have;
        out.push_back(row);
        row = tool_row("pop:max", ToolCategory::Money, "PO", "Max popularity", "Level and progress", "Max");
        row.have = have;
        out.push_back(row);
    }

    const auto tank = m_tank.read(ctx.now);
    const std::string level =
        tank ? std::format("{} of {} L", core::grouped(tank->level), core::grouped(tank->capacity)) : std::string();
    row = tool_row("fuel:fill", ToolCategory::Fuel, "FU", "Fill fuel tank", "Station tank to max", "Fill");
    row.have = level;
    out.push_back(row);
    row = tool_row("fuel:add", ToolCategory::Fuel, "FU", "Station fuel", "Station tank, 100 L per step", "Add", true);
    row.have = level;
    out.push_back(row);
    row = tool_row("fuel:empty", ToolCategory::Fuel, "FU", "Empty fuel tank", "Station tank to 0 L", "Empty");
    row.have = level;
    out.push_back(row);
    row = tool_row("fuel:half", ToolCategory::Fuel, "FU", "Fuel tank to half", "Station tank to 50 percent", "Set");
    row.have = level;
    out.push_back(row);
    row = tool_row("fuel:low", ToolCategory::Fuel, "FU", "Fuel tank almost empty", "Station tank to 5 percent", "Set");
    row.have = level;
    out.push_back(row);
}

ToolResult EconomyTools::add_money(double amount, double now)
{
    if (!m_wallet.add(static_cast<float>(amount), now))
    {
        return failed("AddMoney failed");
    }
    const auto after = m_wallet.read(now);
    const std::string text = amount > 0 ? "Added " + dollars(amount) : "Removed " + dollars(-amount);
    return done(after ? std::format("{} (now {})", text, dollars(*after)) : text,
                core::UndoStep{core::UndoStep::Kind::Money, amount, {}});
}

ToolResult EconomyTools::remove_money(core::GiveAmount amount, double now)
{
    const auto money = m_wallet.read(now);
    if (!money)
    {
        return failed("the wallet isn't readable");
    }
    const double most = std::max(static_cast<double>(*money), 0.0);
    const double take = amount == core::GiveAmount::Max
                            ? most
                            : std::min(most, static_cast<double>(core::amount_count(amount, 0)) * k_money_step);
    if (take < 1.0)
    {
        return failed("the wallet is empty");
    }
    return add_money(-take, now);
}

bool EconomyTools::update_happy(UObject* game_state, std::int32_t count)
{
    FunctionCall call(game_state, STR("UpdateHappyAngry"));
    return call.set<std::int32_t>("Count", count) && call.set<UObject*>("Instaginator", nullptr) &&
           call.set<std::uint8_t>("SourceOfRenown", k_renown_cheats) && call.set_string("HappyReason", L"Host tools") &&
           call.invoke();
}

ToolResult EconomyTools::add_popularity(const ToolContext& ctx, core::GiveAmount amount)
{
    if (amount == core::GiveAmount::Max)
    {
        return max_popularity(ctx);
    }
    const auto before = popularity(ctx.now);
    if (!before)
    {
        return failed("RenownSubsystem.RenownPopularity isn't readable");
    }
    const auto steps = core::amount_count(amount, 0);
    const auto points = static_cast<std::int32_t>(std::max<std::int64_t>(1, steps * before->bar / 10));
    if (!update_happy(ctx.game_state, points))
    {
        return failed("GSSGameState:UpdateHappyAngry failed");
    }
    const auto after = popularity(ctx.now);
    return done(std::format("Added {} popularity points (level {} now {})", points, before->level,
                            after ? after->level : before->level));
}

ToolResult EconomyTools::max_popularity(const ToolContext& ctx)
{
    FunctionCall call(m_singletons.find(L"RenownSubsystem", ctx.now), STR("ForceSetMaxRenown"));
    if (!call.valid() || !call.invoke())
    {
        return failed("RenownSubsystem:ForceSetMaxRenown failed");
    }
    update_happy(ctx.game_state, 0); // redraws the HUD
    const auto after = popularity(ctx.now);
    return done(after ? std::format("Popularity set to the top (level {} of {})", after->level, after->cap)
                      : std::string("Popularity set to the top"));
}

ToolResult EconomyTools::add_fuel(float litres, double now)
{
    const auto before = m_tank.read(now);
    if (!before || !m_tank.add(litres, now))
    {
        return failed("the station tank isn't readable");
    }
    const auto after = m_tank.read(now);
    const float moved = after ? after->level - before->level : litres;
    if (std::fabs(moved) < 0.5f)
    {
        return failed(litres > 0 ? "the station tank is full" : "the station tank is empty");
    }
    return done(std::format("{} {} L of fuel (tank now {} L)", moved > 0 ? "Added" : "Removed",
                            core::grouped(std::fabs(moved)), core::grouped(after ? after->level : 0.f)),
                core::UndoStep{core::UndoStep::Kind::Fuel, moved, {}});
}

ToolResult EconomyTools::fill_tank(core::GiveAmount amount, double now, bool whole)
{
    const auto tank = m_tank.read(now);
    if (!tank)
    {
        return failed("the station tank isn't readable");
    }
    const float room = std::max(tank->capacity - tank->level, 0.f);
    const float litres = whole || amount == core::GiveAmount::Max
                             ? room
                             : std::min(room, static_cast<float>(core::amount_count(amount, 0)) * k_fuel_step);
    return add_fuel(litres, now);
}

ToolResult EconomyTools::empty_tank(double now)
{
    const auto tank = m_tank.read(now);
    return tank ? add_fuel(-tank->level, now) : failed("the station tank isn't readable");
}

std::optional<ToolResult> EconomyTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount amount)
{
    if (id == "money:10k")
    {
        return add_money(k_quick_money, ctx.now);
    }
    if (id == "money:add")
    {
        const double steps = static_cast<double>(core::amount_count(amount, 0));
        return add_money(amount == core::GiveAmount::Max ? k_money_most : steps * k_money_step, ctx.now);
    }
    if (id == "money:remove")
    {
        return remove_money(amount, ctx.now);
    }
    if (id == "pop:add")
    {
        return add_popularity(ctx, amount);
    }
    if (id == "pop:max")
    {
        return max_popularity(ctx);
    }
    if (id == "fuel:fill" || id == "fuel:add")
    {
        return fill_tank(amount, ctx.now, id == "fuel:fill");
    }
    if (id == "fuel:empty")
    {
        return empty_tank(ctx.now);
    }
    if (id == "fuel:half" || id == "fuel:low")
    {
        const auto tank = m_tank.read(ctx.now);
        return tank
                   ? add_fuel(core::tank_change(tank->level, tank->capacity, id == "fuel:half" ? 0.5f : 0.05f), ctx.now)
                   : failed("the station tank isn't readable");
    }
    return std::nullopt;
}

bool EconomyTools::undo(const core::UndoStep& step, double now)
{
    switch (step.kind)
    {
    case core::UndoStep::Kind::Money:
        return m_wallet.add(static_cast<float>(-step.amount), now);
    case core::UndoStep::Kind::Fuel:
        return m_tank.add(static_cast<float>(-step.amount), now);
    default:
        return false;
    }
}

} // namespace gsscoop::game
