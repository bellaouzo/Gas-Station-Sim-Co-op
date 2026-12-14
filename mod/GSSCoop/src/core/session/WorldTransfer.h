#pragma once
// Sending the host's save in chunks (docs/protocol.md, "World").
#include "core/protocol/WorldMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace gsscoop::core
{

// zlib's CRC-32
std::uint32_t crc32(std::span<const std::uint8_t> data);

// Steam's default send buffer is 512 KB; staying well under it means a send never fails for space.
inline constexpr std::uint32_t k_world_window = 4 * static_cast<std::uint32_t>(k_world_chunk_size);

// Host side of one transfer. Keeps at most k_world_window bytes sent but not acknowledged.
class WorldSender
{
  public:
    explicit WorldSender(std::shared_ptr<const Bytes> data) : m_data(std::move(data)) {}

    // the chunks to send now
    std::vector<WorldChunkMsg> start() { return fill(); }
    std::vector<WorldChunkMsg> on_ack(std::uint32_t received);

    bool done() const { return m_acked >= size(); }
    std::uint32_t acked() const { return m_acked; }

  private:
    std::uint32_t size() const { return static_cast<std::uint32_t>(m_data->size()); }
    std::vector<WorldChunkMsg> fill();

    std::shared_ptr<const Bytes> m_data;
    std::uint32_t m_sent{};
    std::uint32_t m_acked{};
};

// Client side. Chunks arrive in order on the reliable channel; anything else is a broken transfer.
class WorldReceiver
{
  public:
    enum class Step
    {
        More,
        Done, // complete and the CRC matches
        Bad,
    };

    void begin(const WorldBeginMsg& begin);
    Step on_chunk(const WorldChunkMsg& chunk);

    bool started() const { return m_started; }
    // still the count after take()
    std::uint32_t received() const { return m_received; }
    std::uint32_t size() const { return m_info.size; }
    const WorldBeginMsg& info() const { return m_info; }
    Bytes take() { return std::move(m_data); }

  private:
    WorldBeginMsg m_info;
    Bytes m_data;
    std::uint32_t m_received{};
    bool m_started{};
};

} // namespace gsscoop::core
