#pragma once
#include "core/Transport.h"

#include <map>
#include <optional>
#include <vector>

namespace gsscoop::test
{

// No network. Tests override send/disconnect and can set round trip times per peer.
class StubTransport : public core::Transport
{
  public:
    void send(core::PeerId, core::Bytes, core::Channel) override {}
    void disconnect(core::PeerId) override {}
    std::vector<core::TransportEvent> poll() override { return {}; }
    void stop() override {}
    bool running() const override { return true; }

    std::optional<int> round_trip_ms(core::PeerId peer) const override
    {
        const auto it = rtt.find(peer);
        return it == rtt.end() ? std::nullopt : std::optional<int>(it->second);
    }

    std::map<core::PeerId, int> rtt;
};

} // namespace gsscoop::test
