#pragma once
// Packets and bytes in and out per message type, counted by the Session. The type is a packet's first byte.
#include "core/protocol/MsgType.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace gsscoop::core
{

struct NetCount
{
    std::uint64_t packets{};
    std::uint64_t bytes{};

    void add(std::size_t size)
    {
        ++packets;
        bytes += size;
    }
};

struct NetTypeStats
{
    std::uint8_t type{};
    NetCount in;
    NetCount out;
};

class NetStats
{
  public:
    void sent(std::span<const std::uint8_t> packet) { record(packet, false); }
    void received(std::span<const std::uint8_t> packet) { record(packet, true); }
    void reset() { *this = NetStats{}; }

    const NetCount& total_in() const { return m_in; }
    const NetCount& total_out() const { return m_out; }
    const NetTypeStats& at(std::uint8_t type) const { return m_types[type]; }
    // Types that were sent or received, the most bytes first.
    std::vector<NetTypeStats> rows() const;

  private:
    void record(std::span<const std::uint8_t> packet, bool in);

    std::array<NetTypeStats, 256> m_types{};
    NetCount m_in;
    NetCount m_out;
};

// "ShelfDelta", or "type 77" for a byte that is no message type
std::string msg_type_name(std::uint8_t type);
// "1.2 KB", "3.4 MB"
std::string byte_text(std::uint64_t bytes);

} // namespace gsscoop::core
