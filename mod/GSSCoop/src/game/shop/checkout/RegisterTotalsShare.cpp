#include "RegisterTotalsShare.h"

#include "CashRegister.h"
#include "CashTotals.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"

#include <format>
#include <map>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "checkout";
constexpr auto k_cat = core::LogCat::Checkout;

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : std::string("?");
}

std::string describe(const core::RegisterTotalsMsg& t)
{
    return std::format("{} of {} scanned, {} missed, {} checkout(s) at {:.2f} s a product", t.scanned, t.products,
                       t.failed, t.checkouts, t.average);
}

UObject* register_of(const EntityRegistry& entities, core::NetId id)
{
    for (const auto& [reg_id, reg] : cash::registers(entities))
    {
        if (reg_id == id)
        {
            return reg;
        }
    }
    return nullptr;
}

} // namespace

void RegisterTotalsShare::routes(SyncRouter& router)
{
    router.on<core::RegisterCountedMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::RegisterCountedMsg& m) { on_counted(ctx, from, m); });
    router.on<core::RegisterTotalsMsg>([this](SyncContext&, core::PlayerId, const core::RegisterTotalsMsg& m) {
        if (m_running)
        {
            m_sync.on_host(m);
        }
    });
}

void RegisterTotalsShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = check_totals_layout(k_system);
}

void RegisterTotalsShare::stop()
{
    m_running = false;
    m_sync.clear();
    m_poll.reset();
    m_announced.clear();
    m_reporters.clear();
    m_seen.clear();
    m_sent = 0;
    m_reports = 0;
    m_applied = 0;
}

std::string RegisterTotalsShare::dump() const
{
    return std::format("register totals: {} sent, {} reported, {} applied", m_sent, m_reports, m_applied);
}

void RegisterTotalsShare::tick(SyncContext& ctx)
{
    if (!m_running || (m_role == core::Role::Client && !ctx.session.active()) || !m_poll.due(ctx.now))
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        host_tick(ctx);
    }
    else
    {
        client_tick(ctx);
    }
}

// The register's counts, read again only when its counters or its number of checkouts moved. The mod's
// own writes drop the register from m_seen, since they can change the times alone.
const core::RegisterCounts* RegisterTotalsShare::counts_of(core::NetId id, UObject* station, bool& fresh)
{
    fresh = false;
    const auto mark = read_mark(station);
    auto it = m_seen.find(id);
    if (mark && it != m_seen.end() && it->second.mark == *mark)
    {
        return &it->second.counts;
    }
    auto counts = mark ? read_counts(station) : std::nullopt;
    if (!counts)
    {
        m_seen.erase(id);
        return nullptr;
    }
    fresh = true;
    Seen& seen = m_seen[id] = Seen{*mark, std::move(*counts)};
    return &seen.counts;
}

void RegisterTotalsShare::host_tick(SyncContext& ctx)
{
    std::map<core::NetId, core::RegisterCounts> now;
    for (const auto& [id, station] : cash::registers(ctx.entities))
    {
        bool fresh = false;
        if (const auto* counts = counts_of(id, station, fresh); counts && fresh)
        {
            now[id] = *counts;
        }
    }
    if (now.empty())
    {
        return;
    }
    for (const auto& msg : m_sync.changed(now))
    {
        ctx.out.broadcast(msg);
        ++m_sent;
        if (m_announced.insert(msg.station).second)
        {
            log_info(k_system, std::format("register {} ({}) totals: {}; the players get these", msg.station,
                                           name_of(ctx.entities.actor(msg.station)), describe(msg)));
        }
        else
        {
            trace(k_cat, k_system, "sent register {} totals: {}", msg.station, describe(msg));
        }
    }
}

void RegisterTotalsShare::client_tick(SyncContext& ctx)
{
    for (const auto& [id, station] : cash::registers(ctx.entities))
    {
        bool fresh = false;
        const core::RegisterCounts* local = counts_of(id, station, fresh);
        if (!local)
        {
            continue;
        }
        // A reading that didn't move adds nothing to report; the host's totals may still be due.
        if (auto counted = fresh ? m_sync.observe(id, *local, ctx.now) : std::nullopt)
        {
            trace(k_cat, k_system, "register {} counted here: +{} products, +{} scanned, +{} missed, {} time(s)", id,
                  counted->products, counted->scanned, counted->failed, counted->times.size());
            ctx.out.to_host(std::move(*counted));
            ++m_reports;
        }
        else if (const auto host = m_sync.due(id, *local, ctx.now, k_hold))
        {
            const std::int32_t had_scanned = local->scanned;
            const std::int32_t had_products = local->products;
            const bool written = write_totals(station, *host);
            m_seen.erase(id); // local is gone with it
            ++m_applied;
            if (auto after = read_counts(station))
            {
                m_sync.applied(id, *after);
            }
            const std::string line = std::format("register {} ({}) set to the host's totals: {} (had {} of {}){}", id,
                                                 name_of(station), describe(*host), had_scanned, had_products,
                                                 written ? "" : ", but they couldn't be written");
            if (m_announced.insert(id).second || !written)
            {
                log_info(k_system, line);
            }
            else
            {
                trace(k_cat, k_system, "{}", line);
            }
        }
    }
}

void RegisterTotalsShare::on_counted(SyncContext& ctx, core::PlayerId from, const core::RegisterCountedMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    UObject* station = register_of(ctx.entities, msg.station);
    const auto local = station ? read_counts(station) : std::nullopt;
    if (!local)
    {
        log_warn(k_system,
                 std::format("player {} counted at register {}, but it isn't a register here", from, msg.station));
        return;
    }
    ++m_reports;
    const core::RegisterCounts next = core::add_counted(*local, msg);
    const bool written = write_counts(station, next);
    m_seen.erase(msg.station);
    if (m_reporters.insert({from, msg.station}).second || !written)
    {
        log_info(k_system,
                 std::format("player {} counted at register {} ({}): +{} scanned, +{} missed, +{} products, {} "
                             "checkout time(s); {}",
                             from, msg.station, name_of(station), msg.scanned, msg.failed, msg.products,
                             msg.times.size(), written ? "added here and sent to everyone" : "couldn't write it here"));
    }
}

void RegisterTotalsShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& [station_id, station] : cash::registers(ctx.entities))
    {
        if (const auto counts = read_counts(station))
        {
            ctx.out.to_player(id, core::totals_of(station_id, *counts));
        }
    }
}

} // namespace gsscoop::game
