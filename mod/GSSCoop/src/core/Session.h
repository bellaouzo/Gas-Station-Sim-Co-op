#pragma once
// Protocol state machine for host and client. Pure logic: runs on the game thread, talks to a
// Transport, and reports what happened as SessionEvents for the game layer to apply.
#include "Protocol.h"
#include "Transport.h"
#include "Types.h"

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

struct SessionConfig
{
    Role role{Role::Host};
    std::string player_name{"Player"};
};

namespace ev
{
struct Welcomed { PlayerId your_id; };            // client: handshake accepted
struct Rejected { RejectReason reason; std::string message; };
struct RemoteJoined { PlayerInfo player; };
struct RemoteLeft { PlayerId id; };
struct RemoteTransform { PlayerTransform transform; };
struct Ended { std::string reason; };              // client: lost/closed connection to host
} // namespace ev

using SessionEvent =
    std::variant<ev::Welcomed, ev::Rejected, ev::RemoteJoined, ev::RemoteLeft, ev::RemoteTransform, ev::Ended>;

class Session
{
  public:
    Session(Transport& transport, SessionConfig config);

    // The local map; the host rejects clients on a different map (protocol.md, Reject reason 2).
    void set_map(std::string map) { m_map = std::move(map); }

    void handle(const TransportEvent& event);
    void send_local_pose(const Pose& pose, double time);
    std::vector<SessionEvent> take_events();

    Role role() const { return m_config.role; }
    PlayerId local_id() const { return m_local_id; }
    bool active() const { return m_local_id != k_no_player; }
    std::size_t remote_count() const { return m_remotes.size(); }

  private:
    struct Remote
    {
        PeerId peer{};               // host only: connection of this client
        PlayerId id{k_no_player};    // k_no_player until the host accepts its Hello
        std::string name;
    };

    void host_receive(PeerId peer, const Message& msg);
    void host_hello(PeerId peer, const HelloMsg& hello);
    void host_disconnected(PeerId peer);
    void client_receive(const Message& msg);
    void reject(PeerId peer, RejectReason reason, std::string message);
    void send_to_clients(const Message& msg, Channel channel, PeerId except);
    PlayerId next_free_id() const;
    Remote* find_by_peer(PeerId peer);

    Transport& m_transport;
    SessionConfig m_config;
    std::string m_map;
    PlayerId m_local_id{k_no_player};
    PeerId m_host_peer{};  // client only
    bool m_connected{};    // client only: transport reached the host
    std::uint32_t m_seq{};
    std::vector<Remote> m_remotes;
    std::vector<SessionEvent> m_events;
};

} // namespace gsscoop::core
