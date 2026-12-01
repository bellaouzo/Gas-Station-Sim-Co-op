#pragma once
// Abstract transport so Session stays testable with a fake. net/EnetTransport is the real one.
#include "Types.h"

#include <cstdint>

namespace gsscoop::core
{

enum class Channel : std::uint8_t
{
    Reliable = 0,    // ordered + reliable: handshake, joins/leaves, world events
    Unreliable = 1,  // sequenced, may drop: transforms
};
inline constexpr int k_channel_count = 2;

struct TransportEvent
{
    enum class Kind
    {
        Connected,     // host: a client connected. client: we reached the host.
        Disconnected,  // peer gone (or our connection to the host failed/closed)
        Received,
    };

    Kind kind{};
    PeerId peer{};
    Bytes data;  // Received only
};

class Transport
{
  public:
    virtual ~Transport() = default;
    virtual void send(PeerId peer, Bytes data, Channel channel) = 0;
    // Graceful: queued packets (e.g. a Reject) are flushed before the peer is dropped.
    virtual void disconnect(PeerId peer) = 0;
};

} // namespace gsscoop::core
