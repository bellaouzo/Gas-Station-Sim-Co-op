#pragma once
// One Session on a fake transport that keeps what was sent.
#include "core/session/Session.h"
#include "StubTransport.h"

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

} // namespace gsscoop::test
