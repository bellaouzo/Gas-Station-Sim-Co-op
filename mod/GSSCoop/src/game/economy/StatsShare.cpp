#include "StatsShare.h"

#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/mirror/MirrorTargets.h"
#include "PlayerStats.h"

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
const core::LogCat k_cat = core::log_cat_of(k_system);
constexpr const char* k_add_value = "/Script/GSS2.StatKeeper:AddValue";
// Calls UStatKeeper::AddValue directly, so the hook above never sees it: TIP_TIMES +1 for the local
// player when a fill ends within 0.25 L of the target.
constexpr const char* k_fuel_finish = "/Script/GSS2.FuelStation:FinishFuelMiniGame";

// Callers of AddValue that run for customers and employees. The host runs these for its own actors, so a
// client's copy must not count again.
constexpr const char* k_host_logic[] = {
    "/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:Task Result",
    "/Game/Blueprints/AI/Humans/Task/TakeToilet.TakeToilet_C:ExecuteUbergraph_TakeToilet",
    "/Game/Blueprints/AI/Humans/Employees/Employee_Cleaning.Employee_Cleaning_C:ExecuteUbergraph_Employee_Cleaning",
    "/Game/Blueprints/AI/Humans/Employees/Employee_Fuel.Employee_Fuel_C:ExecuteUbergraph_Employee_Fuel",
};

std::string counter_name(std::uint8_t counter)
{
    return counter < core::k_station_counters.size() ? std::string(core::k_station_counters[counter].name)
                                                     : std::format("counter {}", counter);
}

std::string players_text(const std::vector<core::PlayerId>& players)
{
    std::string text = players.size() > 1 ? "players " : "player ";
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        text += std::format("{}{}", i == 0 ? "" : (i + 1 == players.size() ? " and " : ", "), players[i]);
    }
    return text;
}

std::string stat_text(std::uint8_t stat, float amount)
{
    return std::format("{} {:+.2f}", core::stat_name(stat), amount);
}

} // namespace

StatsShare::~StatsShare()
{
    if (stat_credit_sink() == this)
    {
        set_stat_credit_sink(nullptr);
    }
}

void StatsShare::install(HookRegistry& hooks)
{
    hooks.on(
        k_add_value, k_system, [this](HookCall& call) { before_add_value(call); },
        [this](HookCall& call) {
            const auto stat = call.get<std::uint8_t>("Stat");
            const auto amount = call.get<float>("AddedValue");
            if (stat && amount)
            {
                if (call.self() == m_watched_keeper)
                {
                    m_native.on_hooked(*stat, *amount);
                }
                on_add_value(*stat, *amount);
            }
        });
    hooks.on(
        k_fuel_finish, k_system, [this](HookCall&) { before_native_adds(); },
        [this](HookCall&) { after_native_adds(); });
    for (const char* path : k_host_logic)
    {
        hooks.on(
            path, k_system, [this](HookCall&) { m_host_logic.enter(HookRegistry::frame()); },
            [this](HookCall&) { m_host_logic.leave(HookRegistry::frame()); });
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
    router.on<core::StatCreditMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::StatCreditMsg& m) { on_stat_credit(ctx, m); });
}

void StatsShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
    m_now = ctx.now;
    m_counters.check_layout();
    player_stats::check_layout(k_system);
    if (m_role == core::Role::Host)
    {
        set_stat_credit_sink(this);
    }
    log_info(k_system, m_role == core::Role::Host ? "sending the station stats to clients"
                                                  : "copying the station stats from the host");
    m_first_totals = true;
    m_keeper_warned = false;
    m_stats_forwarded = 0;
    m_credited = 0;
    m_changes = 0;
}

void StatsShare::stop()
{
    m_running = false;
    if (stat_credit_sink() == this)
    {
        set_stat_credit_sink(nullptr);
    }
    m_book.close({});
    m_credit_keeper = nullptr;
    m_native.reset();
    m_watched_keeper = nullptr;
    m_sync.reset();
    m_poll.reset();
    m_added.clear();
    m_credits.clear();
    m_host_logic.reset();
}

bool StatsShare::in_host_logic() const
{
    return m_host_logic.inside(HookRegistry::frame());
}

void StatsShare::on_add_value(std::uint8_t stat, float amount)
{
    if (!m_running || m_role != core::Role::Client || in_host_logic() || replaying())
    {
        return;
    }
    const core::StatAddedMsg msg{stat, amount};
    if (msg.valid())
    {
        m_added.push_back(msg);
    }
}

void StatsShare::before_native_adds()
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    if (!m_native.active())
    {
        m_watched_keeper = keeper(m_now);
    }
    m_native.begin(player_stats::read(m_watched_keeper));
}

// The client's own copy of the native already counted it in its profile; the host repeats it held, as
// for any StatAdded, so its challenges count it once.
void StatsShare::after_native_adds()
{
    if (!m_native.active())
    {
        return;
    }
    const auto adds = m_native.end(player_stats::read(m_watched_keeper));
    if (m_native.active())
    {
        return;
    }
    m_watched_keeper = nullptr;
    for (const auto& msg : adds)
    {
        if (in_host_logic() || replaying())
        {
            continue;
        }
        m_added.push_back(msg);
        log_info(k_system, std::format("this player's fill added {} natively; sending it to the host",
                                       stat_text(msg.stat, msg.amount)));
    }
}

void StatsShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    m_now = ctx.now;
    // A fill never spans frames; one left open means its post hook didn't run.
    m_native.reset();
    m_watched_keeper = nullptr;
    const bool active = ctx.session.active();
    for (const auto& [player, msg] : std::exchange(m_credits, {}))
    {
        ctx.out.to_player(player, msg);
    }
    if (m_role == core::Role::Client)
    {
        for (const auto& msg : std::exchange(m_added, {}))
        {
            if (active)
            {
                ctx.out.to_host(msg);
                ++m_stats_forwarded;
                trace(k_cat, k_system, "sent stat {} {:+.2f} to the host", msg.stat, msg.amount);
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
        if (log_on(k_cat))
        {
            log_verbose(k_system, std::format("sent local {} {:.2f}", counter_name(c.counter), c.value));
        }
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
    const bool named = m_first_totals || log_on(k_cat);
    bool wrote = false;
    std::string applied;
    for (const auto& total : m.totals)
    {
        if (total.counter < core::k_station_counters.size() && m_counters.write(total.counter, total.value, ctx.now))
        {
            m_sync.set_known(total.counter, total.value);
            wrote = true;
            if (named)
            {
                applied += std::format(" {}={:.2f}", counter_name(total.counter), total.value);
            }
        }
    }
    if (!wrote)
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
    const std::size_t before = m_changes;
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
            if (log_on(k_cat))
            {
                log_verbose(k_system, std::format("player {} {} {:.2f}, now {:.2f}", from, counter_name(change.counter),
                                                  change.value, *merged));
            }
        }
    }
    // The new totals go to everyone on the next tick, not at the next poll.
    if (m_changes != before)
    {
        m_poll.reset();
    }
}

void StatsShare::on_stat_added(SyncContext& ctx, core::PlayerId from, const core::StatAddedMsg& m)
{
    if (!m_running)
    {
        return;
    }
    // The client counted it in its own profile; here it only feeds what the add drives, like challenges.
    ReplayScope replay;
    if (!player_stats::add_held(keeper(ctx.now), m.stat, m.amount))
    {
        warn_no_keeper();
        return;
    }
    ++m_stats_forwarded;
    if (log_on(k_cat))
    {
        log_verbose(k_system,
                    std::format("player {} {}; the host's own count is kept", from, stat_text(m.stat, m.amount)));
    }
}

UObject* StatsShare::keeper(double now)
{
    return player_stats::keeper(m_local.character(now));
}

void StatsShare::warn_no_keeper()
{
    if (!std::exchange(m_keeper_warned, true))
    {
        log_warn(k_system, "no StatKeeper:AddValue on the local character; players' stats are not counted here");
    }
}

bool StatsShare::open_credit(std::vector<core::PlayerId> players, bool host_keeps)
{
    if (!m_running || m_role != core::Role::Host || m_book.is_open())
    {
        return false;
    }
    UObject* own = keeper(m_now);
    if (!own || !m_book.open(std::move(players), host_keeps, player_stats::read(own)))
    {
        return false;
    }
    m_credit_keeper = own;
    return true;
}

// The host's Blueprints add to its own StatKeeper (GSSFunctionLibrary:GetStatKeeper is the local
// player's). While a credit is open the count is lowered first, so the add puts it back where it was.
void StatsShare::before_add_value(HookCall& call)
{
    if (!m_book.is_open() || call.self() != m_credit_keeper)
    {
        return;
    }
    const auto stat = call.get<std::uint8_t>("Stat");
    const auto amount = call.get<float>("AddedValue");
    if (!stat || !amount || !m_book.on_add(*stat, *amount))
    {
        return;
    }
    if (float* count = player_stats::slot(m_credit_keeper, *stat))
    {
        *count = core::held_value(*stat, *amount, *count);
    }
}

void StatsShare::close_credit()
{
    if (!m_book.is_open())
    {
        return;
    }
    UObject* own = std::exchange(m_credit_keeper, nullptr);
    const auto closed = m_book.close(player_stats::read(own));
    for (const auto& [stat, value] : closed.restore)
    {
        if (float* count = player_stats::slot(own, stat))
        {
            *count = value;
        }
    }
    const std::string who = players_text(closed.players);
    if (closed.credits.empty())
    {
        log_verbose(k_system, std::format("{}'s serve added no personal stats here", who));
        return;
    }
    std::string text;
    for (const auto& credit : closed.credits)
    {
        text += (text.empty() ? "" : ", ") + stat_text(credit.stat, credit.amount);
        for (const core::PlayerId player : closed.players)
        {
            m_credits.emplace_back(player, credit);
            ++m_credited;
        }
    }
    log_info(k_system, std::format("{}'s serve added {} here; credited to {}, {}", who, text,
                                   closed.players.size() > 1 ? "each of them" : "them",
                                   closed.host_keeps ? "and counted for the host too" : "the host's own count kept"));
}

void StatsShare::on_stat_credit(SyncContext& ctx, const core::StatCreditMsg& m)
{
    if (!m_running || m_role != core::Role::Client)
    {
        return;
    }
    UObject* own = keeper(ctx.now);
    // Not sent back as StatAdded: the host's challenges counted it already.
    ReplayScope replay;
    if (!player_stats::add(own, m.stat, m.amount))
    {
        warn_no_keeper();
        log_verbose(k_system, std::format("the host credited {}; not counted", stat_text(m.stat, m.amount)));
        return;
    }
    ++m_credited;
    const float* count = player_stats::slot(own, m.stat);
    log_info(k_system,
             std::format("the host credited {} for a serve by this player; the count is now {}",
                         stat_text(m.stat, m.amount), count ? std::format("{:.0f}", *count) : std::string("not kept")));
}

std::string StatsShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    return std::format("stats: {} stat adds forwarded, {} stat credits, {} station counter changes", m_stats_forwarded,
                       m_credited, m_changes);
}

} // namespace gsscoop::game
