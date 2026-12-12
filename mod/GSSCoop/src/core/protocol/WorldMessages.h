#pragma once
// The host's save sent to a client before it loads (docs/protocol.md, "World"); part of the Message variant.
#include "core/Types.h"
#include "MsgType.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>

namespace gsscoop::core
{

inline constexpr std::uint32_t k_max_world_size = 64u * 1024 * 1024;
inline constexpr std::size_t k_world_chunk_size = 60000; // fits a blob

struct WorldBeginMsg
{
    static constexpr MsgType k_type = MsgType::WorldBegin;
    std::uint32_t size{}; // 1 to k_max_world_size
    std::uint32_t crc{};  // CRC-32 of the whole file
    std::string file;     // the host's file name, for logs
    std::string map;      // the level the save is for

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

enum class WorldWaitReason : std::uint8_t
{
    Intro = 1,   // the host is still in the new-game intro; its save follows once it ends
    NewGame = 2, // the host's world is a new game whose intro just ended; its save follows now
};

// Host to a client fetching the world, before or instead of WorldBegin. Repeated while the host holds the
// request, so the client knows it is still wanted.
struct WorldWaitMsg
{
    static constexpr MsgType k_type = MsgType::WorldWait;
    WorldWaitReason reason{WorldWaitReason::Intro};
    std::uint16_t seconds{}; // about how long until the save is sent; 0 = unknown
    std::string map;         // the host's level, for the client's own new game

    static constexpr auto k_fields = std::tuple{&WorldWaitMsg::reason, &WorldWaitMsg::seconds, &WorldWaitMsg::map};
    bool valid() const { return reason == WorldWaitReason::Intro || reason == WorldWaitReason::NewGame; }
};

} // namespace gsscoop::core
