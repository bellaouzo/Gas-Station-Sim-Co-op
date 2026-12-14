#include "NetWindow.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <vector>

namespace gsscoop::core
{
namespace
{

std::string rate_text(std::uint64_t bytes, double seconds)
{
    return byte_text(static_cast<std::uint64_t>(std::llround(static_cast<double>(bytes) / seconds))) + "/s";
}

} // namespace

std::optional<std::string> NetWindow::report(const NetStats& stats, double now, std::size_t most)
{
    // A new session counts from zero again.
    const bool restarted = stats.total_out().packets < m_start.total_out().packets ||
                           stats.total_in().packets < m_start.total_in().packets;
    if (m_started < 0.0 || restarted)
    {
        m_start = stats;
        m_started = now;
        return std::nullopt;
    }
    const double span = now - m_started;
    if (span < k_report_interval)
    {
        return std::nullopt;
    }
    struct Row
    {
        std::uint8_t type;
        std::uint64_t bytes;
        std::uint64_t packets;
    };
    std::vector<Row> rows;
    for (const NetTypeStats& row : stats.rows())
    {
        const NetCount& before = m_start.at(row.type).out;
        if (row.out.bytes > before.bytes)
        {
            rows.push_back({row.type, row.out.bytes - before.bytes, row.out.packets - before.packets});
        }
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.bytes > b.bytes; });
    const NetCount& out = stats.total_out();
    const NetCount& in = stats.total_in();
    std::string line = std::format("net over {:.0f} s: out {} ({:.0f} packets/s), in {} ({:.0f} packets/s)", span,
                                   rate_text(out.bytes - m_start.total_out().bytes, span),
                                   static_cast<double>(out.packets - m_start.total_out().packets) / span,
                                   rate_text(in.bytes - m_start.total_in().bytes, span),
                                   static_cast<double>(in.packets - m_start.total_in().packets) / span);
    for (std::size_t i = 0; i < rows.size() && i < most; ++i)
    {
        line += std::format("{} {} {} ({:.0f}/s)", i == 0 ? "; most out:" : ",", msg_type_name(rows[i].type),
                            rate_text(rows[i].bytes, span), static_cast<double>(rows[i].packets) / span);
    }
    m_start = stats;
    m_started = now;
    return line;
}

} // namespace gsscoop::core
