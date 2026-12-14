#include "WorldTransfer.h"

#include <algorithm>
#include <array>

namespace gsscoop::core
{
namespace
{

std::array<std::uint32_t, 256> make_crc_table()
{
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < 256; ++i)
    {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k)
        {
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        }
        table[i] = c;
    }
    return table;
}

} // namespace

std::uint32_t crc32(std::span<const std::uint8_t> data)
{
    static const auto table = make_crc_table();
    std::uint32_t c = 0xFFFFFFFFu;
    for (const std::uint8_t b : data)
    {
        c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

std::vector<WorldChunkMsg> WorldSender::on_ack(std::uint32_t received)
{
    // acks never go backwards or past what was sent
    m_acked = std::max(m_acked, std::min(received, m_sent));
    return fill();
}

std::vector<WorldChunkMsg> WorldSender::fill()
{
    std::vector<WorldChunkMsg> out;
    while (m_sent < size() && m_sent - m_acked < k_world_window)
    {
        const std::uint32_t n = std::min(static_cast<std::uint32_t>(k_world_chunk_size), size() - m_sent);
        const auto first = m_data->begin() + m_sent;
        out.push_back(WorldChunkMsg{m_sent, Bytes(first, first + n)});
        m_sent += n;
    }
    return out;
}

void WorldReceiver::begin(const WorldBeginMsg& begin)
{
    m_info = begin;
    m_data.clear();
    m_data.reserve(begin.size);
    m_received = 0;
    m_started = true;
}

WorldReceiver::Step WorldReceiver::on_chunk(const WorldChunkMsg& chunk)
{
    if (!m_started || chunk.offset != m_received || chunk.data.size() > m_info.size - m_received)
    {
        return Step::Bad;
    }
    m_data.insert(m_data.end(), chunk.data.begin(), chunk.data.end());
    m_received += static_cast<std::uint32_t>(chunk.data.size());
    if (m_received < m_info.size)
    {
        return Step::More;
    }
    return crc32(m_data) == m_info.crc ? Step::Done : Step::Bad;
}

} // namespace gsscoop::core
