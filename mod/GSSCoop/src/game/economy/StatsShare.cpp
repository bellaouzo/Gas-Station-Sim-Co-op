#include "StatsShare.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/mirror/MirrorTargets.h"

#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "stats";
constexpr const char* k_add_value = "/Script/GSS2.StatKeeper:AddValue";

// Callers of AddValue that run for customers and employees. The host runs these for its own actors, so a
// client's copy must not count again.
constexpr const char* k_host_logic[] = {
    "/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:Task Result",
    "/Game/Blueprints/AI/Humans/Task/TakeToilet.TakeToilet_C:ExecuteUbergraph_TakeToilet",
    "/Game/Blueprints/AI/Humans/Employees/Employee_Cleaning.Employee_Cleaning_C:ExecuteUbergraph_Employee_Cleaning",
    "/Game/Blueprints/AI/Humans/Employees/Employee_Fuel.Employee_Fuel_C:ExecuteUbergraph_Employee_Fuel",
};

// AGSSPlayerCharacter.StatKeeper (0x8E8)
const Prop<UObject*> k_stat_keeper{L"StatKeeper"};
const LayoutTable k_keeper_layout{"player stats", {{L"/Script/GSS2.GSSPlayerCharacter", {&k_stat_keeper}}}};

std::string counter_name(std::uint8_t counter)
{
    return counter < core::k_station_counters.size() ? std::string(core::k_station_counters[counter].name)
                                                     : std::format("counter {}", counter);
}

} // namespace

void StatsShare::install(HookRegistry& hooks)
{
    hooks.post(k_add_value, k_system, [this](HookCall& call) {
        const auto stat = call.get<std::uint8_t>("Stat");
        const auto amount = call.get<float>("AddedValue");
        if (stat && amount)
        {
            on_add_value(*stat, *amount);
        }
    });
    for (const char* path : k_host_logic)
    {
        hooks.on(
            path, k_system, [this](HookCall&) { ++m_host_logic_depth; },
            [this](HookCall&) {
                if (m_host_logic_depth > 0)
                {
                    --m_host_logic_depth;
                }
            });
    }
}

void StatsShare::routes(SyncRouter& router)
{
    router.on<core::StationTotalsMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::StationTotalsMsg& m) { on_totals(ctx, m); });
    router.on<core::StationChangesMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::StationChangesMsg& m) { on_changes(ctx, from, m); });
    router.on<core::StatAddedMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::StatAddedMsg& m) { on_stat_added(ctx, from, m); });
}

void StatsShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
    m_counters.check_layout();
    check_layout(k_system, k_keeper_layout);
    log_info(k_system, m_role == core::Role::Host ? "sending the station stats to clients"
                                                  : "copying the station stats from the host");
    m_first_totals = true;
    m_keeper_warned = false;
    m_stats_forwarded = 0;
    m_changes = 0;
}

void StatsShare::stop()
{
    m_running = false;
    m_sync.reset();
    m_poll.reset();
    m_added.clear();
    m_host_logic_depth = 0;
}

void StatsShare::on_add_value(std::uint8_t stat, float amount)
{
    if (!m_running || m_role != core::Role::Client || m_host_logic_depth > 0 || replaying())
    {
        return;
    }
    const core::StatAddedMsg msg{stat, amount};
    if (msg.valid())
    {
        m_added.push_back(msg);
    }
}

void StatsShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    // Calls nest inside one frame; a depth left over means a post hook didn't run.
    m_host_logic_depth = 0;
    const bool active = ctx.session.active();
    if (m_role == core::Role::Client)
    {
        for (const auto& msg : std::exchange(m_added, {}))
        {
            if (active)
            {
                ctx.out.to_host(msg);
                ++m_stats_forwarded;
                log_verbose(k_system, std::format("sent stat {} {:+.2f} to the host", msg.stat, msg.amount));
            }
        }
    }
    if (!m_poll.due(ctx.now))
    {
        return;
    }
    const core::CounterReading reading = m_counters.read(ctx.now);
    if (m_role == core::Role::Host)
    {
        if (auto totals = m_sync.host_changed(reading))
        {
            ctx.out.broadcast(core::StationTotalsMsg{std::move(*totals)});
        }
        return;
    }
    if (active)
    {
        report_local(ctx, reading);
    }
    else
    {
        m_sync.local_changes(reading); // only the baseline before Welcome
    }
}

void StatsShare::report_local(SyncContext& ctx, const core::CounterReading& local)
{
    auto changes = m_sync.local_changes(local);
    if (changes.empty())
    {
        return;
    }
    for (const auto& c : changes)
    {
        log_verbose(k_system, std::format("sent local {} {:.2f}", counter_name(c.counter), c.value));
    }
    m_changes += changes.size();
    ctx.out.to_host(core::StationChangesMsg{std::move(changes)});
}

void StatsShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_running)
    {
        ctx.out.to_player(id, core::StationTotalsMsg{core::StatsSync::all(m_counters.read(ctx.now))});
    }
}

void StatsShare::on_totals(SyncContext& ctx, const core::StationTotalsMsg& m)
{
    if (!m_running)
    {
        return;
    }
    // Report a change made since the last poll before overwriting it, or it would be lost.
    report_local(ctx, m_counters.read(ctx.now));
    std::string applied;
    for (const auto& total : m.totals)
    {
        if (total.counter < core::k_station_counters.size() && m_counters.write(total.counter, total.value, ctx.now))
        {
            m_sync.set_known(total.counter, total.value);
            applied += std::format(" {}={:.2f}", counter_name(total.counter), total.value);
        }
    }
    if (applied.empty())
    {
        return;
    }
    if (std::exchange(m_first_totals, false))
    {
        log_info(k_system, "using the host's station stats:" + applied);
    }
    else
    {
        log_verbose(k_system, "host's station stats:" + applied);
    }
}

void StatsShare::on_changes(SyncContext& ctx, core::PlayerId from, const core::StationChangesMsg& m)
{
    if (!m_running)
    {
        return;
    }
    const core::CounterReading current = m_counters.read(ctx.now);
    for (const auto& change : m.changes)
    {
        if (change.counter >= current.size() || !current[change.counter])
        {
            continue;
        }
        const auto merged = core::StatsSync::merge(change.counter, *current[change.counter], change.value);
        if (!merged)
        {
            log_warn(k_system, std::format("player {} sent {} {:.2f}; ignored", from, counter_name(change.counter),
                                           change.value));
            continue;
        }
        if (m_counters.write(change.counter, *merged, ctx.now))
        {
            ++m_changes;
            log_verbose(k_system, std::format("player {} {} {:.2f}, now {:.2f}", from, counter_name(change.counter),
                                              change.value, *merged));
        }
    }
}

void StatsShare::on_stat_added(SyncContext& ctx, core::PlayerId from, const core::StatAddedMsg& m)
{
    if (!m_running)
    {
        return;
    }
    UObject* keeper = k_stat_keeper.object(m_local.pawn(ctx.now));
    FunctionCall call(keeper, STR("AddValue"));
    const bool ok = call.valid() && call.set<std::uint8_t>("Stat", m.stat) && call.set<float>("AddedValue", m.amount);
    if (!ok)
    {
        if (!std::exchange(m_keeper_warned, true))
        {
            log_warn(k_system, "no StatKeeper:AddValue on the local character; players' stats are not counted here");
        }
        return;
    }
    ReplayScope replay;
    call.invoke();
    ++m_stats_forwarded;
    log_verbose(k_system, std::format("player {} stat {} {:+.2f}", from, m.stat, m.amount));
}

std::string StatsShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("stats: {} stat adds forwarded, {} station counter changes", m_stats_forwarded, m_changes);
}

} // namespace gsscoop::game
