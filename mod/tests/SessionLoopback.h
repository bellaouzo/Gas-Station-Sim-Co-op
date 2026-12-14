#pragma once
// Host and client Sessions over a fake transport, delivered in memory.
#include "Check.h"
#include "core/session/Session.h"
#include "StubTransport.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace gsscoop::test
{

using namespace gsscoop::core;

using Kind = TransportEvent::Kind;

struct Sent
{
    PeerId peer;
    Bytes data;
    Channel channel;
};

class FakeTransport final : public StubTransport
{
  public:
    void send(PeerId peer, Bytes data, Channel channel) override { sent.push_back({peer, std::move(data), channel}); }
    void disconnect(PeerId peer) override { disconnects.push_back(peer); }

    std::vector<Sent> sent;
    std::vector<PeerId> disconnects;
};

struct Node
{
    Node(Role role, std::string name, std::string map, GameIdentity identity = SessionConfig{}.identity,
         std::string room = {}, std::uint64_t rejoin_token = 0)
        : session(transport,
                  SessionConfig{role, std::move(name), std::move(identity), false, std::move(room), rejoin_token})
    {
        session.set_map(std::move(map));
    }

    Node(SessionConfig config, std::string map) : session(transport, std::move(config))
    {
        session.set_map(std::move(map));
    }

    void collect()
    {
        for (auto& e : session.take_events())
        {
            events.push_back(std::move(e));
        }
    }

    FakeTransport transport;
    Session session;
    std::vector<SessionEvent> events;
};

inline constexpr PeerId k_host_peer = 1;    // how every client's transport names the host
inline constexpr PeerId k_first_peer = 100; // clients are 100, 101, ... on the host side

// Host and N client Sessions wired together in memory.
class Loopback
{
  public:
    explicit Loopback(std::string map = "Station", GameIdentity host_identity = SessionConfig{}.identity,
                      std::string room = {})
        : m_map(std::move(map)), m_host(Role::Host, "Host", m_map, std::move(host_identity), std::move(room))
    {
    }

    virtual ~Loopback() = default;

    Node& host() { return m_host; }
    Node& client(std::size_t i) { return *m_clients[i]; }
    static PeerId peer_of(std::size_t i) { return k_first_peer + static_cast<PeerId>(i); }

    std::size_t connect(std::string name, std::string map = {}, GameIdentity identity = SessionConfig{}.identity,
                        std::string room = {}, std::uint64_t rejoin_token = 0)
    {
        const std::size_t i = open(std::move(name), std::move(map), std::move(identity), std::move(room), rejoin_token);
        pump();
        return i;
    }

    // connects without delivering anything yet
    std::size_t open(std::string name, std::string map = {}, GameIdentity identity = SessionConfig{}.identity,
                     std::string room = {}, std::uint64_t rejoin_token = 0)
    {
        return add(std::make_unique<Node>(Role::Client, std::move(name), map.empty() ? m_map : map, std::move(identity),
                                          std::move(room), rejoin_token));
    }

    // a client that only downloads the host's save, connected without delivering anything yet
    std::size_t open_fetch(std::string name, std::string map = "Menu_Map4")
    {
        SessionConfig config{Role::Client, std::move(name)};
        config.fetch_world = true;
        return add(std::make_unique<Node>(std::move(config), std::move(map)));
    }

    void drop(std::size_t i)
    {
        drop_quiet(i);
        pump();
    }

    // both sides time out instead of closing
    void lose(std::size_t i)
    {
        drop_quiet(i, true);
        pump();
    }

    void pump()
    {
        while (deliver_round())
        {
        }
        m_host.collect();
        for (auto& c : m_clients)
        {
            c->collect();
        }
    }

  protected:
    // What a node's transport lets through this round. Node 0 is the host, node i + 1 is client i.
    virtual std::vector<Sent> outgoing(std::size_t, FakeTransport& from) { return std::exchange(from.sent, {}); }
    // what the node still holds for the peer, sent before the connection closes
    virtual std::vector<Sent> held_for(std::size_t, PeerId) { return {}; }
    virtual bool holding() const { return false; }

    bool deliver_round()
    {
        // Like disconnect_later, a disconnect only lands after the sends queued before it.
        const std::vector<std::size_t> drops = take_drops();
        bool moved = !drops.empty();
        for (auto& s : outgoing(0, m_host.transport))
        {
            moved |= to_client(std::move(s));
        }
        for (std::size_t i = 0; i < m_clients.size(); ++i)
        {
            for (auto& s : outgoing(i + 1, client(i).transport))
            {
                moved |= to_host(i, std::move(s));
            }
        }
        for (const std::size_t i : drops)
        {
            for (auto& s : held_for(0, peer_of(i)))
            {
                to_client(std::move(s));
            }
            for (auto& s : held_for(i + 1, k_host_peer))
            {
                to_host(i, std::move(s));
            }
            drop_quiet(i);
        }
        return moved || holding();
    }

  private:
    std::size_t add(std::unique_ptr<Node> node)
    {
        m_clients.push_back(std::move(node));
        m_open.push_back(true);
        const std::size_t i = m_clients.size() - 1;
        m_host.session.handle({Kind::Connected, peer_of(i), {}});
        client(i).session.handle({Kind::Connected, k_host_peer, {}});
        return i;
    }

    std::vector<std::size_t> take_drops()
    {
        std::vector<std::size_t> drops;
        for (const PeerId p : std::exchange(m_host.transport.disconnects, {}))
        {
            drops.push_back(p - k_first_peer);
        }
        for (std::size_t i = 0; i < m_clients.size(); ++i)
        {
            if (!std::exchange(client(i).transport.disconnects, {}).empty())
            {
                drops.push_back(i);
            }
        }
        return drops;
    }

    bool to_client(Sent s)
    {
        const std::size_t i = s.peer - k_first_peer;
        CHECK(i < m_clients.size());
        if (i >= m_clients.size() || !m_open[i])
        {
            return false;
        }
        client(i).session.handle({Kind::Received, k_host_peer, std::move(s.data)});
        return true;
    }

    bool to_host(std::size_t i, Sent s)
    {
        CHECK_EQ(s.peer, k_host_peer);
        if (!m_open[i])
        {
            return false;
        }
        m_host.session.handle({Kind::Received, peer_of(i), std::move(s.data)});
        return true;
    }

    void drop_quiet(std::size_t i, bool lost = false)
    {
        if (i < m_open.size() && m_open[i])
        {
            m_open[i] = false;
            m_host.session.handle({Kind::Disconnected, peer_of(i), {}, lost});
            client(i).session.handle({Kind::Disconnected, k_host_peer, {}, lost});
        }
    }

    std::string m_map;
    Node m_host;
    std::vector<std::unique_ptr<Node>> m_clients;
    std::vector<bool> m_open;
};

template <class T> std::vector<T> events_of(const std::vector<SessionEvent>& events)
{
    std::vector<T> out;
    for (const auto& e : events)
    {
        if (const auto* t = std::get_if<T>(&e))
        {
            out.push_back(*t);
        }
    }
    return out;
}

template <class M> struct Got
{
    PlayerId from;
    M msg;
};

// The shared-state messages of one type the session passed on, with who they came from.
template <class M> std::vector<Got<M>> received_of(const std::vector<SessionEvent>& events)
{
    std::vector<Got<M>> out;
    for (const auto& r : events_of<ev::Received>(events))
    {
        if (const auto* m = std::get_if<M>(r.msg.get()))
        {
            out.push_back({r.from, *m});
        }
    }
    return out;
}

template <class T> std::vector<T> take_of(Node& node)
{
    auto out = events_of<T>(node.events);
    node.events.clear();
    return out;
}

inline bool has_left(const std::vector<SessionEvent>& events, PlayerId id)
{
    const auto left = events_of<ev::RemoteLeft>(events);
    return std::any_of(left.begin(), left.end(), [&](const ev::RemoteLeft& e) { return e.id == id; });
}

inline Pose pose_at(float x)
{
    return Pose{{x, 2.0f, 3.0f}, {0.0f, 90.0f, 0.0f}, {}};
}

inline void clear_all(Loopback& lb, std::size_t clients)
{
    lb.host().events.clear();
    for (std::size_t i = 0; i < clients; ++i)
    {
        lb.client(i).events.clear();
    }
}

} // namespace gsscoop::test
