#pragma once
// host/client protocol state machine, pure logic; the game layer applies the SessionEvents it emits
#include "core/protocol/MessageRef.h"
#include "core/protocol/SessionMessages.h"
#include "core/protocol/WorldMessages.h"
#include "core/Transport.h"
#include "core/Types.h"
#include "core/Version.h"
#include "NetStats.h"
#include "RejoinTable.h"
#include "WorldTransfer.h"

#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <variant>
#include <vector>

namespace gsscoop::core
{

enum class Role
{
    Host,
    Client,
};

inline constexpr double k_hello_timeout = 5.0;
inline constexpr double k_world_stall_timeout = 20.0;
inline constexpr double k_ping_interval = 0.5; // seconds between ping readings for players()

struct SessionConfig
{
    Role role{Role::Host};
    std::string player_name{"Player"};
    GameIdentity identity{k_mod_version, 0, {}};
    bool fetch_world{};           // client: only download the host's save, never join as a player
    std::string room;             // host: required of every Hello unless empty; client: sent in its Hello
    std::uint64_t rejoin_token{}; // client: from this host's earlier Welcome, to get the same player id back
    std::uint64_t player_key{};   // client: core::player_key, so the host finds what it kept of this player
};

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

class Session
{
  public:
    Session(Transport& transport, SessionConfig config);

    // host rejects clients that are on a different map
    void set_map(std::string map) { m_map = std::move(map); }

    void handle(const TransportEvent& event);
    // host: drops connections that never sent Hello and save transfers that stopped moving
    void tick(double now);
    void send_local_pose(const Pose& pose, double time);

    // host only, reliable; ignored on a client
    void broadcast(MessageRef msg);
    void broadcast_unreliable(MessageRef msg);
    // host only: every client but one, to relay what that client sent
    void broadcast_except(PlayerId except, MessageRef msg, Channel channel);
    void send_to_player(PlayerId id, MessageRef msg);
    // client only, after Welcome
    void send_to_host(MessageRef msg);
    void send_to_host_unreliable(MessageRef msg);
    std::vector<SessionEvent> take_events();

    // Sorted by id, ourselves included; empty on a client before Welcome. Kept until the players change
    // or tick() says the pings are due, since a ping asks the transport. Copy it to keep it past the
    // next call that changes the session.
    const std::vector<PlayerView>& players() const;
    // True for this player and for every other one in the session now.
    bool has_player(PlayerId id) const;
    // host only: Reject{Kicked}, drop the peer and tell everyone it left. Also clears a held slot.
    bool kick(PlayerId id);
    // host: ids held for clients that lost their connection
    const RejoinTable& held_slots() const { return m_rejoin; }
    // host: the player_key this player sent in its Hello; 0 for none or an unknown player
    std::uint64_t player_key(PlayerId id) const;
    // Tells the other side (every client, or the host) we are leaving on purpose. The transport should be
    // stopped right after, which flushes it.
    void say_goodbye(LeaveReason reason);

    // host: answer a WorldRequested with the save, or refuse it
    void serve_world(PeerId peer, std::shared_ptr<const Bytes> data, std::string file);
    void refuse_world(PeerId peer, std::string message);
    // host: tells a client waiting for the save why it comes later, and keeps its fetch from timing out
    void hold_world(PeerId peer, WorldWaitReason reason, std::uint16_t seconds);
    // client with fetch_world: bytes received so far, and the total (0 until the host starts)
    std::uint32_t world_received() const { return m_world.received(); }
    std::uint32_t world_size() const { return m_world.started() ? m_world.size() : 0; }

    Role role() const { return m_config.role; }
    PlayerId local_id() const { return m_local_id; }
    bool active() const { return m_local_id != k_no_player; }
    // client only: the transport reached the host
    bool connected() const { return m_connected; }
    std::size_t remote_count() const { return m_remotes.size(); }
    // host: at least one client has been welcomed as a player
    bool has_clients() const;

    // every packet this session sent or received
    const NetStats& stats() const { return m_stats; }
    // sends the transport dropped since this session began
    std::uint64_t send_failures() const { return m_transport.send_failures() - m_failures_before; }

  private:
    struct Remote
    {
        PeerId peer{};            // host only
        PlayerId id{k_no_player}; // k_no_player until the host accepts its Hello
        std::string name;
        bool fetching{}; // host only: asked for the save, not a player
        std::optional<WorldSender> sender;
        std::optional<double> waiting_since; // host only: set by tick, reset when a transfer moves on
        std::uint32_t last_acked{};
        std::uint64_t token{}; // host only: the rejoin token sent in its Welcome
        std::uint64_t key{};   // host only: from its Hello
    };

    void host_receive(PeerId peer, Message& msg);
    void host_hello(PeerId peer, const HelloMsg& hello);
    bool host_refuses(PeerId peer, const HelloMsg& hello, bool check_map);
    void host_world_hello(PeerId peer, Remote& client, const HelloMsg& hello);
    // a Hello with the token of a connection the host still thinks is up: that one is gone
    void drop_stale_holder(PeerId peer, std::uint64_t token);
    std::uint64_t new_token();
    void host_world_ack(Remote& client, const WorldAckMsg& ack);
    // true if msg was part of the save transfer
    bool client_world(const Message& msg);
    void client_welcome(const WelcomeMsg& welcome);
    void host_disconnected(PeerId peer, bool lost);
    void client_disconnected(bool lost, const std::string& reason);
    void client_end(std::string reason, bool reached_host, bool timed_out);
    void client_receive(Message& msg);
    void reject(PeerId peer, RejectReason reason, std::string message);
    void send_to_clients(MessageRef msg, Channel channel, PeerId except);
    Bytes encode_checked(MessageRef msg);
    void transmit(PeerId peer, Bytes bytes, Channel channel);
    // gives up the oldest held slot when nothing else is free
    PlayerId next_free_id();
    void released(const RejoinTable::Slot& slot, ev::SlotEnd why);
    Remote* find_by_peer(PeerId peer);

    Transport& m_transport;
    SessionConfig m_config;
    std::string m_map;
    PlayerId m_local_id{k_no_player};
    PeerId m_host_peer{}; // client only
    bool m_connected{};   // client only, set once the transport reaches the host
    bool m_ended{};       // client only: Ended was raised, so a later disconnect is not news
    std::uint32_t m_seq{};
    std::vector<Remote> m_remotes;
    WorldReceiver m_world; // client with fetch_world
    std::vector<SessionEvent> m_events;
    std::set<MsgType> m_truncated_types;
    NetStats m_stats;
    std::uint64_t m_failures_before{};
    RejoinTable m_rejoin; // host only
    double m_now{};       // host: from the last tick
    double m_next_ping{};
    mutable std::vector<PlayerView> m_players;
    mutable bool m_players_stale{true};
    std::mt19937_64 m_rng{std::random_device{}()};
};

} // namespace gsscoop::core
