#pragma once
// The host's save sent to a client before it loads (docs/protocol.md, "World"); part of the Message variant.
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace gsscoop::core
{

inline constexpr std::uint32_t k_max_world_size = 64u * 1024 * 1024;
inline constexpr std::size_t k_world_chunk_size = 60000;  // fits a blob

struct WorldBeginMsg
{
    std::uint32_t size{};  // 1 to k_max_world_size
    std::uint32_t crc{};   // CRC-32 of the whole file
    std::string file;      // the host's file name, for logs
    std::string map;       // the level the save is for
};

// In order, on the reliable channel; offset is where data goes in the file.
struct WorldChunkMsg
{
    std::uint32_t offset{};
    Bytes data;
};

// Bytes the client has so far; the host keeps a bounded amount unacknowledged.
struct WorldAckMsg
{
    std::uint32_t received{};
};

} // namespace gsscoop::core
