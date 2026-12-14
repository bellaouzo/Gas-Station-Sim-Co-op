#include "ChartForwarding.h"

#include "game/engine/Log.h"

#include <algorithm>
#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_system = "stats";

const core::ChartKey* find_key(const core::ChartScan& scan, std::string_view key)
{
    const auto it = std::ranges::find(scan, key, &core::ChartKey::key);
    return it == scan.end() ? nullptr : &*it;
}

} // namespace

void ChartForwarding::forward(SyncContext& ctx, const EconomyChart& chart, RC::Unreal::UObject* economy,
                              const core::ChartScan& local, core::ChartReplica& replica)
{
    for (const std::string& key : m_bases.moved(local))
    {
        const core::ChartKey* here = find_key(local, key);
        auto text = chart.export_entry(economy, key);
        if (!here || !text)
        {
            continue;
        }
        const std::string* base = m_bases.base(key);
        const core::ChartDelta delta = core::chart_delta(base ? *base : std::string(), *text);
        if (!delta.ok && !std::exchange(m_read_warned, true))
        {
            log_warn(k_system, std::format("PC economy chart entry {} doesn't read here; what this player added to "
                                           "it isn't sent to the host",
                                           key));
        }
        if (delta.ok && !delta.text.empty())
        {
            send(ctx, key, delta);
        }
        m_bases.based(key, std::move(*text), here->total);
        replica.accept_local(key, here->total);
    }
}

void ChartForwarding::send(SyncContext& ctx, const std::string& key, const core::ChartDelta& delta)
{
    const auto parts =
        core::valid_chart_key(key) ? core::split_chart_add(key, delta.text) : std::vector<core::EconomyAddMsg>{};
    if (parts.empty())
    {
        if (!std::exchange(m_long_warned, true))
        {
            log_warn(k_system, std::format("what this player added to PC economy chart entry {} can't be sent ({} "
                                           "bytes)",
                                           key, delta.text.size()));
        }
        return;
    }
    for (const auto& part : parts)
    {
        ctx.out.to_host(part);
    }
    ++m_sent;
    log_info(k_system, std::format("sent the host what this player added to PC economy chart entry {} ({:+.2f})", key,
                                   delta.total));
}

void ChartForwarding::written(const std::string& key, const std::string& text, const core::ChartScan& after)
{
    if (const core::ChartKey* here = find_key(after, key))
    {
        m_bases.based(key, text, here->total);
    }
}

void ChartForwarding::rebase(const EconomyChart& chart, RC::Unreal::UObject* economy, const core::ChartScan& local)
{
    for (const std::string& key : m_bases.moved(local))
    {
        const core::ChartKey* here = find_key(local, key);
        if (auto text = here ? chart.export_entry(economy, key) : std::nullopt)
        {
            m_bases.based(key, std::move(*text), here->total);
        }
    }
    m_bases.prune(local);
}

void ChartForwarding::on_part(core::PlayerId from, const core::EconomyAddMsg& m, const EconomyChart& chart,
                              RC::Unreal::UObject* economy)
{
    auto done = m_inbox.on_part(from, m);
    if (!done)
    {
        return;
    }
    const auto current = economy ? chart.export_entry(economy, done->key) : std::nullopt;
    const auto sum = economy ? core::chart_add(current.value_or(std::string()), done->text) : std::nullopt;
    const bool ok = sum && (current ? chart.write_entry(economy, done->key, sum->text)
                                    : chart.add_entry(economy, done->key, sum->text));
    if (!ok)
    {
        const auto line = std::format("what player {} added to PC economy chart entry {} didn't apply here; "
                                      "not counted",
                                      from, done->key);
        if (!std::exchange(m_apply_warned, true))
        {
            log_warn(k_system, line);
        }
        else
        {
            log_verbose(k_system, line);
        }
        return;
    }
    ++m_counted;
    log_info(k_system, std::format("counted what player {} added to PC economy chart entry {} here ({:+.2f}{})", from,
                                   done->key, sum->total, current ? "" : ", a new entry"));
}

void ChartForwarding::reset()
{
    m_bases.reset();
    m_inbox.reset();
    m_sent = 0;
    m_counted = 0;
    m_read_warned = m_long_warned = m_apply_warned = false;
}

std::string ChartForwarding::dump(core::Role role) const
{
    if (role == core::Role::Host)
    {
        return std::format("{} client additions counted", m_counted);
    }
    return std::format("{} own additions sent", m_sent);
}

} // namespace gsscoop::game
