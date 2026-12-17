#pragma once
// what a Session tells the game layer: one SessionEvent for each thing that happened
#include "core/protocol/MessageRef.h"
#include "core/protocol/SessionMessages.h"
#include "core/protocol/WorldMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace gsscoop::core
{

namespace ev
{
struct Welcomed
{
    PlayerId your_id;
    std::uint64_t rejoin_token{};
}; // client only
struct Rejected
{
    RejectReason reason;
    std::string message;
};
struct RemoteJoined
{
    PlayerInfo player;
    bool rejoined{}; // host: came back to the slot held for it after a lost connection
};
struct RemoteLeft
{
    PlayerId id;
    bool timed_out{};
    bool held{}; // host: its id is kept for k_rejoin_grace in case it comes back
    std::string name;
};
enum class SlotEnd : std::uint8_t
{
    Expired, // nobody came back within k_rejoin_grace
    GivenUp, // the session was full and a new player needed the id
    Kicked,
};
// Host only: a slot held for a dropped player is free again.
struct SlotReleased
{
    PlayerId id{k_no_player};
    std::string name;
    SlotEnd why{SlotEnd::Expired};
};
struct RemoteTransform
{
    PlayerTransform transform;
};
// Client only: the host left, dropped us or never answered. was_joined: the host had welcomed us.
// lost: the connection timed out instead of being closed.
struct Ended
{
    std::string reason;
    bool reached_host{true};
    bool was_joined{};
    bool lost{};
};
// Never a reject. On the host: per joining player. On the client: after Welcome, player is the host.
struct DlcMismatch
{
    PlayerId player;
    std::string name;
    std::vector<std::uint32_t> only_host;
    std::vector<std::uint32_t> only_client;
};
// A shared-state message for the sync systems, which check its direction. from: the sending client on the
// host, k_host_player on a client (relayed messages name their player inside).
struct Received
{
    PlayerId from;
    std::shared_ptr<const Message> msg;
};
struct WorldRequested
{
    PeerId peer;
    std::string name;
}; // host only; answer with serve_world
struct WorldReceived
{
    Bytes data;
    std::string file;
    std::string map;
}; // client with fetch_world
// Client with fetch_world: the host holds the request (WorldWaitMsg), so the save comes later.
struct WorldWait
{
    WorldWaitReason reason{WorldWaitReason::Intro};
    std::uint16_t seconds{};
    std::string map;
};
// A message of this type was sent with a string or list cut short. Raised once per type and session.
struct Truncated
{
    MsgType type;
};
// Host only: a joiner was refused for its GSSCoop version. nullopt when the versions can't be ordered.
struct VersionRefused
{
    std::optional<bool> joiner_newer;
};
// Host only: a joiner was refused for running another game build.
struct BuildRefused
{
    std::string name;
    std::uint32_t joiner_build{};
    std::uint32_t host_build{};
};
} // namespace ev

using SessionEvent =
    std::variant<ev::Welcomed, ev::Rejected, ev::RemoteJoined, ev::RemoteLeft, ev::SlotReleased, ev::RemoteTransform,
                 ev::Ended, ev::DlcMismatch, ev::WorldRequested, ev::WorldReceived, ev::WorldWait, ev::Truncated,
                 ev::Received, ev::VersionRefused, ev::BuildRefused>;

} // namespace gsscoop::core
