#include "NetStats.h"

#include <algorithm>
#include <format>

namespace gsscoop::core
{

void NetStats::record(std::span<const std::uint8_t> packet, bool in)
{
    if (packet.empty())
    {
        return;
    }
    NetTypeStats& row = m_types[packet[0]];
    (in ? row.in : row.out).add(packet.size());
    (in ? m_in : m_out).add(packet.size());
}

std::vector<NetTypeStats> NetStats::rows() const
{
    std::vector<NetTypeStats> out;
    for (std::size_t i = 0; i < m_types.size(); ++i)
    {
        const NetTypeStats& row = m_types[i];
        if (row.in.packets || row.out.packets)
        {
            out.push_back(row);
            out.back().type = static_cast<std::uint8_t>(i);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const NetTypeStats& a, const NetTypeStats& b) {
        return a.in.bytes + a.out.bytes > b.in.bytes + b.out.bytes;
    });
    return out;
}

std::string byte_text(std::uint64_t bytes)
{
    if (bytes < 1024)
    {
        return std::format("{} B", bytes);
    }
    if (bytes < 1024 * 1024)
    {
        return std::format("{:.1f} KB", static_cast<double>(bytes) / 1024.0);
    }
    return std::format("{:.1f} MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
}

} // namespace gsscoop::core
