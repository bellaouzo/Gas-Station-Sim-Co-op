#pragma once
// The host's save sent to a client before it loads (docs/protocol.md, "World"); part of the Message variant.
#include "MsgType.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

inline constexpr std::uint32_t k_max_world_size = 64u * 1024 * 1024;
inline constexpr std::size_t k_world_chunk_size = 60000;  // fits a blob

struct WorldBeginMsg
{
    static constexpr MsgType k_type = MsgType::WorldBegin;
    std::uint32_t size{};  // 1 to k_max_world_size
    std::uint32_t crc{};   // CRC-32 of the whole file
    std::string file;      // the host's file name, for logs
    std::string map;       // the level the save is for

    static constexpr auto k_fields =
        std::tuple{&WorldBeginMsg::size, &WorldBeginMsg::crc, &WorldBeginMsg::file, &WorldBeginMsg::map};
    bool valid() const { return size > 0 && size <= k_max_world_size && !file.empty(); }
};

// In order, on the reliable channel; offset is where data goes in the file.
struct WorldChunkMsg
{
    static constexpr MsgType k_type = MsgType::WorldChunk;
    std::uint32_t offset{};
    Bytes data;

    static constexpr auto k_fields = std::tuple{&WorldChunkMsg::offset, &WorldChunkMsg::data};
    bool valid() const { return !data.empty() && offset <= k_max_world_size - data.size(); }
};

// Bytes the client has so far; the host keeps a bounded amount unacknowledged.
struct WorldAckMsg
{
    static constexpr MsgType k_type = MsgType::WorldAck;
    std::uint32_t received{};

    static constexpr auto k_fields = std::tuple{&WorldAckMsg::received};
    bool valid() const { return received <= k_max_world_size; }
};

} // namespace gsscoop::core
