// The part of StatsShare that handles messages from other players: the host's station totals and stat
// credits on a client, and a client's counter changes and stat adds on the host.
#include "game/engine/Log.h"
#include "game/mirror/MirrorTargets.h"
#include "PlayerStats.h"
#include "StatsShare.h"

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

std::string counter_name(std::uint8_t counter)
{
    return counter < core::k_station_counters.size() ? std::string(core::k_station_counters[counter].name)
                                                     : std::format("counter {}", counter);
}

std::string stat_text(std::uint8_t stat, float amount)
{
    return std::format("{} {:+.2f}", core::stat_name(stat), amount);
}

} // namespace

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

} // namespace gsscoop::game
