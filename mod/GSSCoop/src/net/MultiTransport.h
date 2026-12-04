#pragma once
// Lets a host accept players over several transports at once (ENet and Steam). Each inner transport
// numbers its own peers, so this one hands out its own ids and maps them back.
#include "core/Transport.h"
#include "core/Types.h"

#include <cstddef>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace gsscoop::net
{

class MultiTransport final : public core::Transport
{
  public:
    // not owned; every one of them must outlive this
    void add(core::Transport& inner) { m_inner.push_back(&inner); }
    std::size_t size() const { return m_inner.size(); }
    // which inner transport a peer came in on, or null
    const core::Transport* source(core::PeerId peer) const;

    void send(core::PeerId peer, core::Bytes data, core::Channel channel) override;
    void disconnect(core::PeerId peer) override;
    std::vector<core::TransportEvent> poll() override;
    void stop() override;
    bool running() const override;
    std::optional<int> round_trip_ms(core::PeerId peer) const override;
    void flush() override;
    std::uint64_t send_failures() const override;

  private:
    struct Route
    {
        std::size_t inner{};
        core::PeerId peer{};
        bool operator<(const Route& o) const { return std::pair(inner, peer) < std::pair(o.inner, o.peer); }
    };

    std::optional<Route> route(core::PeerId outer) const;
    core::PeerId outer_id(const Route& route);

    std::vector<core::Transport*> m_inner;
    std::map<core::PeerId, Route> m_routes;
    std::map<Route, core::PeerId> m_ids;
    core::PeerId m_next_id{1};
};

} // namespace gsscoop::net
