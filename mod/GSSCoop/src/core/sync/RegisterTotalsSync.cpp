#include "RegisterTotalsSync.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>

namespace gsscoop::core
{

RegisterTotalsMsg totals_of(NetId station, const RegisterCounts& counts)
{
    RegisterTotalsMsg msg{station, counts.products, counts.scanned, counts.failed};
    msg.checkouts = static_cast<std::uint32_t>(counts.times.size());
    if (!counts.times.empty())
    {
        const double sum = std::accumulate(counts.times.begin(), counts.times.end(), 0.0);
        msg.average = static_cast<float>(sum / static_cast<double>(counts.times.size()));
    }
    return msg;
}

bool same_totals(const RegisterTotalsMsg& a, const RegisterTotalsMsg& b)
{
    return a.products == b.products && a.scanned == b.scanned && a.failed == b.failed && a.checkouts == b.checkouts &&
           std::fabs(a.average - b.average) < RegisterTotalsSync::k_time_step;
}

RegisterCounts add_counted(RegisterCounts counts, const RegisterCountedMsg& report)
{
    const auto add = [](std::int32_t a, std::int32_t b) {
        return static_cast<std::int32_t>(std::min<std::int64_t>(std::int64_t{a} + b, k_max_register_count));
    };
    counts.products = add(counts.products, report.products);
    counts.scanned = add(counts.scanned, report.scanned);
    counts.failed = add(counts.failed, report.failed);
    for (const float t : report.times)
    {
        if (counts.times.size() < k_max_register_checkouts)
        {
            counts.times.push_back(t);
        }
    }
    return counts;
}

void RegisterTotalsSync::clear()
{
    m_sent.clear();
    m_host.clear();
    m_local.clear();
}

std::vector<RegisterTotalsMsg> RegisterTotalsSync::changed(const std::map<NetId, RegisterCounts>& now)
{
    std::vector<RegisterTotalsMsg> out;
    for (const auto& [station, counts] : now)
    {
        const RegisterTotalsMsg msg = totals_of(station, counts);
        auto it = m_sent.find(station);
        if (it == m_sent.end() || !same_totals(it->second, msg))
        {
            m_sent[station] = msg;
            out.push_back(msg);
        }
    }
    return out;
}

void RegisterTotalsSync::on_host(const RegisterTotalsMsg& msg)
{
    m_host[msg.station] = msg;
}

std::optional<RegisterCountedMsg> RegisterTotalsSync::observe(NetId station, const RegisterCounts& local, double now)
{
    Local& l = m_local[station];
    if (!l.known || !m_host.contains(station))
    {
        l.known = local;
        return std::nullopt;
    }
    const RegisterCounts& was = *l.known;
    RegisterCountedMsg msg{station, local.products - was.products, local.scanned - was.scanned,
                           local.failed - was.failed};
    if (local.times.size() > was.times.size())
    {
        msg.times.assign(local.times.begin() + static_cast<std::ptrdiff_t>(was.times.size()), local.times.end());
        if (msg.times.size() > RegisterCountedMsg::k_max_times)
        {
            msg.times.erase(msg.times.begin(),
                            msg.times.end() - static_cast<std::ptrdiff_t>(RegisterCountedMsg::k_max_times));
        }
    }
    const bool went_down =
        msg.products < 0 || msg.scanned < 0 || msg.failed < 0 || local.times.size() < was.times.size();
    l.known = local;
    if (went_down || !msg.valid())
    {
        return std::nullopt;
    }
    l.changed_at = now;
    return msg;
}

std::optional<RegisterTotalsMsg> RegisterTotalsSync::due(NetId station, const RegisterCounts& local, double now,
                                                         double hold) const
{
    auto host = m_host.find(station);
    if (host == m_host.end() || same_totals(host->second, totals_of(station, local)))
    {
        return std::nullopt;
    }
    if (auto it = m_local.find(station);
        it != m_local.end() && it->second.changed_at && now - *it->second.changed_at < hold)
    {
        return std::nullopt;
    }
    return host->second;
}

void RegisterTotalsSync::applied(NetId station, const RegisterCounts& now)
{
    m_local[station].known = now;
}

} // namespace gsscoop::core
