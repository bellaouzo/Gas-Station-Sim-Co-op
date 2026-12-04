#pragma once
// host/client protocol state machine, pure logic; the game layer applies the SessionEvents it emits
#include "core/protocol/Protocol.h"
#include "core/Transport.h"
#include "core/Types.h"
#include "core/Version.h"
#include "WorldTransfer.h"

#include <memory>
#include <optional>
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

struct SessionConfig
{
    Role role{Role::Host};
    std::string player_name{"Player"};
    GameIdentity identity{k_mod_version, 0, {}};
    bool fetch_world{};  // client: only download the host's save, never join as a player
    std::string room;    // host: required of every Hello unless empty; client: sent in its Hello
};

namespace ev
{
struct Welcomed { PlayerId your_id; };            // client only
struct Rejected { RejectReason reason; std::string message; };
struct RemoteJoined { PlayerInfo player; };
struct RemoteLeft { PlayerId id; bool timed_out{}; };
struct RemoteTransform { PlayerTransform transform; };
// Client only: the host left, dropped us or never answered. was_joined: the host had welcomed us.
struct Ended { std::string reason; bool reached_host{true}; bool was_joined{}; };
// Never a reject. On the host: per joining player. On the client: after Welcome, player is the host.
struct DlcMismatch
{
    PlayerId player;
    std::string name;
    std::vector<std::uint32_t> only_host;
    std::vector<std::uint32_t> only_client;
};
struct EntityBound { EntityBindMsg bind; };        // client only
struct EntityGone { NetId id; };                   // client only
struct MoneyState { float balance; };              // client only
struct MoneyDelta { PlayerId from; float delta; }; // host only
struct TimeSync { TimeSyncMsg time; };             // client only
struct ShelfContents { ShelfContentsMsg contents; }; // client only
struct ShelfStock { ShelfStockMsg stock; };        // client only
struct ShelfDelta { PlayerId from; ShelfDeltaMsg delta; }; // host only
struct LockClaim { PlayerId from; NetId station; };   // host only
struct LockRelease { PlayerId from; NetId station; }; // host only
struct LockState { LockStateMsg state; };             // client only
// On a client, from is the player the host relayed it for.
struct NozzlePose { PlayerId from; NozzlePoseMsg pose; };
struct WarehouseContents { WarehouseContentsMsg contents; };  // client only
struct WarehouseStock { WarehouseStockMsg stock; };           // client only
struct WarehouseDelta { PlayerId from; WarehouseDeltaMsg delta; }; // host only
struct ActionRequest { PlayerId from; ActionRequestMsg request; };  // host only
struct ActionResult { ActionResultMsg result; };                    // client only
struct ActionApplied { ActionAppliedMsg applied; };                 // client only
struct CustomerSpawn { CustomerSpawnMsg spawn; };                   // client only
struct CustomerGone { NetId id; };                                  // client only
struct AiTransforms { AiTransformsMsg transforms; };                // client only
struct CustomerAnim { CustomerAnimMsg anim; };                      // client only
struct CustomerMontage { CustomerMontageMsg montage; };             // client only
struct CustomerTask { CustomerTaskMsg task; };                      // client only
struct CheckoutBasket { CheckoutBasketMsg basket; };                // client only
struct CheckoutResult { PlayerId from; CheckoutResultMsg result; }; // host only
struct FieldValues { FieldValuesMsg values; };                      // client only
struct ForwardedCall { ForwardedCallMsg call; };                    // client only
struct ItemSpawn { ItemSpawnMsg spawn; };                           // client only
struct ItemAnnounce { PlayerId from; ItemAnnounceMsg announce; };   // host only
struct ItemUpdate { PlayerId from; ItemUpdateMsg update; };         // host only
struct ItemState { ItemStateMsg state; };                           // client only
// On a client, from is the player the host relayed it for.
struct ItemTransforms { PlayerId from; ItemTransformsMsg transforms; };
struct ItemGone { PlayerId from; NetId id; };  // from a client on the host, from the host on a client
struct BuildingLevel { BuildingLevelMsg level; };                   // client only
struct MapUnlocked { MapUnlockedMsg map; };                         // client only
struct LevelState { LevelStateMsg state; };                         // client only
struct WorldRequested { PeerId peer; std::string name; };          // host only; answer with serve_world
struct WorldReceived { Bytes data; std::string file; std::string map; }; // client with fetch_world
// A message of this type was sent with a string or list cut short. Raised once per type and session.
struct Truncated { MsgType type; };
} // namespace ev

using SessionEvent = std::variant<ev::Welcomed, ev::Rejected, ev::RemoteJoined, ev::RemoteLeft, ev::RemoteTransform,
                                  ev::Ended, ev::EntityBound, ev::EntityGone, ev::MoneyState, ev::MoneyDelta,
                                  ev::TimeSync, ev::ShelfContents, ev::ShelfStock, ev::ShelfDelta, ev::LockClaim,
                                  ev::LockRelease, ev::LockState, ev::NozzlePose, ev::WarehouseContents,
                                  ev::WarehouseStock,
                                  ev::WarehouseDelta, ev::ActionRequest, ev::ActionResult, ev::ActionApplied,
                                  ev::CustomerSpawn, ev::CustomerGone, ev::AiTransforms,
                                  ev::CustomerAnim, ev::CustomerMontage, ev::CustomerTask,
                                  ev::CheckoutBasket, ev::CheckoutResult, ev::FieldValues,
                                  ev::ForwardedCall, ev::BuildingLevel, ev::MapUnlocked,
                                  ev::LevelState, ev::DlcMismatch,
                                  ev::WorldRequested, ev::WorldReceived, ev::Truncated, ev::ItemSpawn,
                                  ev::ItemAnnounce, ev::ItemUpdate, ev::ItemState, ev::ItemTransforms,
                                  ev::ItemGone>;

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
    void broadcast(const Message& msg);
    void broadcast_unreliable(const Message& msg);
    // host only: every client but one, to relay what that client sent
    void broadcast_except(PlayerId except, const Message& msg, Channel channel);
    void send_to_player(PlayerId id, const Message& msg);
    // client only, after Welcome
    void send_to_host(const Message& msg);
    void send_to_host_unreliable(const Message& msg);
    std::vector<SessionEvent> take_events();

    // sorted by id, ourselves included; empty on a client before Welcome
    std::vector<PlayerView> players() const;
    // host only: Reject{Kicked}, drop the peer and tell everyone it left
    bool kick(PlayerId id);
    // Tells the other side (every client, or the host) we are leaving on purpose. The transport should be
    // stopped right after, which flushes it.
    void say_goodbye(LeaveReason reason);

    // host: answer a WorldRequested with the save, or refuse it
    void serve_world(PeerId peer, std::shared_ptr<const Bytes> data, std::string file);
    void refuse_world(PeerId peer, std::string message);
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

  private:
    struct Remote
    {
        PeerId peer{};               // host only
        PlayerId id{k_no_player};    // k_no_player until the host accepts its Hello
        std::string name;
        bool fetching{};             // host only: asked for the save, not a player
        std::optional<WorldSender> sender;
        std::optional<double> waiting_since;  // host only: set by tick, reset when a transfer moves on
        std::uint32_t last_acked{};
    };

    void host_receive(PeerId peer, const Message& msg);
    void host_hello(PeerId peer, const HelloMsg& hello);
    bool host_refuses(PeerId peer, const HelloMsg& hello, bool check_map);
    void host_world_hello(PeerId peer, Remote& client, const HelloMsg& hello);
    void host_world_ack(Remote& client, const WorldAckMsg& ack);
    // true if msg was part of the save transfer
    bool client_world(const Message& msg);
    void client_welcome(const WelcomeMsg& welcome);
    void host_disconnected(PeerId peer, bool lost);
    void client_disconnected(bool lost, const std::string& reason);
    void client_end(std::string reason, bool reached_host, bool timed_out);
    void client_receive(const Message& msg);
    void reject(PeerId peer, RejectReason reason, std::string message);
    void send_to_clients(const Message& msg, Channel channel, PeerId except);
    Bytes encode_checked(const Message& msg);
    PlayerId next_free_id() const;
    Remote* find_by_peer(PeerId peer);

    Transport& m_transport;
    SessionConfig m_config;
    std::string m_map;
    PlayerId m_local_id{k_no_player};
    PeerId m_host_peer{};  // client only
    bool m_connected{};    // client only, set once the transport reaches the host
    bool m_ended{};        // client only: Ended was raised, so a later disconnect is not news
    std::uint32_t m_seq{};
    std::vector<Remote> m_remotes;
    WorldReceiver m_world;  // client with fetch_world
    std::vector<SessionEvent> m_events;
    std::set<MsgType> m_truncated_types;
};

} // namespace gsscoop::core
