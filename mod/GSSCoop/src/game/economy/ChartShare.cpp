#include "ChartShare.h"

#include "game/engine/Log.h"

#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "stats";
// what a joiner gets of the chart history per pace step
constexpr std::size_t k_join_bytes = 48 * 1024;

} // namespace

void ChartShare::routes(SyncRouter& router)
{
    router.on<core::EconomyDayKeysMsg>(
        [this](SyncContext&, core::PlayerId, const core::EconomyDayKeysMsg& m) { on_keys(m); });
    router.on<core::EconomyDayMsg>([this](SyncContext&, core::PlayerId, const core::EconomyDayMsg& m) { on_part(m); });
    router.on<core::EconomyAddMsg>([this](SyncContext& ctx, core::PlayerId from, const core::EconomyAddMsg& m) {
        if (m_running && m_role == core::Role::Host)
        {
            m_adds.on_part(from, m, m_chart, m_chart.economy(ctx.now));
        }
    });
}

void ChartShare::start(SyncContext& ctx)
{
    stop();
    if (!m_chart.check_layout())
    {
        return;
    }
    m_role = ctx.role;
    m_running = true;
    m_sent = 0;
    m_written = 0;
    m_synced = false;
    m_scan_warned = m_key_warned = m_long_warned = m_write_warned = false;
}

void ChartShare::stop()
{
    m_running = false;
    m_source.reset();
    m_replica.reset();
    m_adds.reset();
    m_joiners.clear();
    m_poll.reset();
    m_join_pace.reset();
    m_stamp.reset();
    m_changed = true;
}

std::optional<core::ChartScan> ChartShare::read(RC::Unreal::UObject* economy)
{
    auto scan = m_chart.scan(economy);
    if (!scan && !std::exchange(m_scan_warned, true))
    {
        log_warn(k_system, "the PC economy chart doesn't read as a map here; it isn't synced until it does");
    }
    return scan;
}

core::LongList<std::string> ChartShare::listed_keys(const core::ChartScan& scan)
{
    core::LongList<std::string> keys;
    for (const core::ChartKey& k : scan)
    {
        if (core::valid_chart_key(k.key))
        {
            keys.push_back(k.key);
        }
        else if (!std::exchange(m_key_warned, true))
        {
            log_warn(k_system, std::format("the PC economy chart has an entry keyed \"{}\"; not sent", k.key));
        }
    }
    return keys;
}

void ChartShare::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    RC::Unreal::UObject* economy = m_chart.economy(ctx.now);
    if (!economy)
    {
        return;
    }
    if (m_role == core::Role::Host && !m_joiners.empty() && m_join_pace.due(ctx.now))
    {
        send_joiners(ctx, economy);
    }
    if (!m_poll.due(ctx.now))
    {
        return;
    }
    // The poll's answer only moves with the chart or with what the host sent since.
    const auto stamp = m_chart.stamp(economy);
    if (stamp && stamp == m_stamp && !m_changed)
    {
        return;
    }
    m_stamp = stamp;
    m_changed = false;
    if (m_role == core::Role::Host)
    {
        host_poll(ctx, economy);
    }
    else
    {
        client_poll(ctx, economy);
    }
}

void ChartShare::host_poll(SyncContext& ctx, RC::Unreal::UObject* economy)
{
    const auto scan = read(economy);
    if (!scan)
    {
        return;
    }
    const auto changes = m_source.scan(*scan);
    if (changes.keys_changed)
    {
        ctx.out.broadcast(core::EconomyDayKeysMsg{listed_keys(*scan)});
    }
    for (const std::string& key : changes.entries)
    {
        if (core::valid_chart_key(key))
        {
            send_entry(ctx, economy, key, std::nullopt);
        }
    }
    if (!changes.entries.empty())
    {
        trace(core::log_cat_of(k_system), k_system, "sent {} changed PC economy chart entries", changes.entries.size());
    }
}

std::size_t ChartShare::send_entry(SyncContext& ctx, RC::Unreal::UObject* economy, const std::string& key,
                                   std::optional<core::PlayerId> to)
{
    const auto text = m_chart.export_entry(economy, key);
    if (!text)
    {
        return 0;
    }
    auto parts = core::split_chart_entry(key, *text);
    if (parts.empty())
    {
        if (!std::exchange(m_long_warned, true))
        {
            log_warn(k_system,
                     std::format("PC economy chart entry {} is {} bytes, too long to send", key, text->size()));
        }
        return 0;
    }
    for (const auto& part : parts)
    {
        if (to)
        {
            ctx.out.to_player(*to, part);
        }
        else
        {
            ctx.out.broadcast(part);
        }
    }
    ++m_sent;
    return text->size();
}

void ChartShare::send_joiners(SyncContext& ctx, RC::Unreal::UObject* economy)
{
    for (auto it = m_joiners.begin(); it != m_joiners.end();)
    {
        auto& [player, queue] = *it;
        std::size_t bytes = 0;
        while (!queue.empty() && bytes < k_join_bytes)
        {
            bytes += send_entry(ctx, economy, queue.front(), player);
            queue.pop_front();
        }
        if (queue.empty())
        {
            log_info(k_system, std::format("sent player {} the PC economy chart history", player));
            it = m_joiners.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void ChartShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    RC::Unreal::UObject* economy = m_chart.economy(ctx.now);
    const auto scan = economy ? read(economy) : std::nullopt;
    if (!scan)
    {
        return;
    }
    core::EconomyDayKeysMsg msg{listed_keys(*scan)};
    ctx.out.to_player(id, msg);
    m_joiners[id] = std::deque<std::string>(msg.keys.begin(), msg.keys.end());
    log_info(k_system, std::format("sending player {} the PC economy charts ({} entries)", id, msg.keys.size()));
}

void ChartShare::on_left(SyncContext&, core::PlayerId id)
{
    m_joiners.erase(id);
    m_adds.drop(id);
}

// A quest catch-up's chart additions are the host's, which counted them already: what came before is sent,
// and what the catch-up added becomes the base.
void ChartShare::before_replay(SyncContext& ctx)
{
    RC::Unreal::UObject* economy = m_running && m_synced ? m_chart.economy(ctx.now) : nullptr;
    if (const auto local = economy ? read(economy) : std::nullopt)
    {
        m_adds.forward(ctx, m_chart, economy, *local, m_replica);
        m_changed = true;
    }
}

void ChartShare::after_replay(SyncContext& ctx)
{
    RC::Unreal::UObject* economy = m_running && m_synced ? m_chart.economy(ctx.now) : nullptr;
    if (const auto local = economy ? read(economy) : std::nullopt)
    {
        m_adds.rebase(m_chart, economy, *local);
        m_changed = true;
    }
}

void ChartShare::on_keys(const core::EconomyDayKeysMsg& m)
{
    if (m_running)
    {
        m_replica.on_keys(m.keys);
        m_changed = true;
    }
}

void ChartShare::on_part(const core::EconomyDayMsg& m)
{
    if (m_running)
    {
        m_replica.on_part(m);
        m_changed = true;
    }
}

// Own additions are sent before the host's entries are written over them. Until the host's whole history is
// here, what the local game adds only becomes the base, since the chart may still hold the save's history.
void ChartShare::client_poll(SyncContext& ctx, RC::Unreal::UObject* economy)
{
    if (!m_replica.has_keys())
    {
        return;
    }
    const auto local = read(economy);
    if (!local)
    {
        return;
    }
    if (m_synced)
    {
        m_adds.forward(ctx, m_chart, economy, *local, m_replica);
    }
    core::ChartReplica::Plan plan = m_replica.plan(*local);
    if (plan.empty())
    {
        m_adds.rebase(m_chart, economy, *local);
        return;
    }
    write_host_entries(economy, plan);
    if (m_replica.complete() && !std::exchange(m_synced, true))
    {
        log_info(k_system, std::format("using the host's PC economy charts ({} entries)", m_replica.entry_count()));
    }
    else
    {
        log_verbose(k_system,
                    plan.rebuild ? std::string("rewrote the PC economy chart from the host's entries")
                                 : std::format("wrote {} PC economy chart entries from the host", plan.entries.size()));
    }
}

void ChartShare::write_host_entries(RC::Unreal::UObject* economy, const core::ChartReplica::Plan& plan)
{
    std::vector<std::string> done;
    std::size_t failed = 0;
    if (plan.rebuild)
    {
        if (m_chart.write_all(economy, m_replica.map_text()))
        {
            done = m_replica.keys();
        }
        else
        {
            ++failed;
        }
    }
    for (const std::string& key : plan.entries)
    {
        const std::string* text = m_replica.text(key);
        if (text && m_chart.write_entry(economy, key, *text))
        {
            done.push_back(key);
        }
        else
        {
            ++failed;
        }
    }
    const auto after = read(economy);
    const bool keys_match = after && m_replica.applied(plan, *after);
    if (after)
    {
        for (const std::string& key : done)
        {
            if (const std::string* text = m_replica.text(key))
            {
                m_adds.written(key, *text, *after);
            }
        }
        m_adds.rebase(m_chart, economy, *after);
    }
    m_written += plan.rebuild ? m_replica.entry_count() : plan.entries.size();
    if ((failed > 0 || !keys_match) && !std::exchange(m_write_warned, true))
    {
        log_warn(k_system, "the host's PC economy chart didn't import here; waiting for its next change");
    }
}

std::string ChartShare::dump() const
{
    if (!m_running)
    {
        return {};
    }
    if (m_role == core::Role::Host)
    {
        return std::format("PC economy chart: {} entries sent, {} joiners still loading, {}", m_sent, m_joiners.size(),
                           m_adds.dump(m_role));
    }
    return std::format("PC economy chart: {} host entries{}, {} written, {}", m_replica.entry_count(),
                       m_replica.complete() ? "" : " (history still coming)", m_written, m_adds.dump(m_role));
}

} // namespace gsscoop::game
