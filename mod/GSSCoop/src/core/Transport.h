#pragma once
// abstract so Session can be tested with a fake transport
#include "Types.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::core
{

enum class Channel : std::uint8_t
{
    Reliable = 0,   // handshake, joins/leaves, world events
    Unreliable = 1, // transforms, sequenced and may drop
};
inline constexpr int k_channel_count = 2;

struct TransportEvent
{
    enum class Kind
    {
        Connected,    // a client connected, or on a client, we reached the host
        Disconnected, // peer gone, or our connection to the host failed/closed
        Received,
    };

    Kind kind{};
    PeerId peer{};
    Bytes data;         // Received only
    bool lost{};        // Disconnected only: timed out or never answered, instead of saying goodbye
    std::string reason; // Disconnected only: why a connection could not even be tried, if known
};

class Transport
{
  public:
    virtual ~Transport() = default;
    virtual void send(PeerId peer, Bytes data, Channel channel) = 0;
    // queued packets (e.g. a Reject) are flushed before the peer is dropped
    virtual void disconnect(PeerId peer) = 0;
    virtual std::vector<TransportEvent> poll() = 0;
    virtual void stop() = 0;
    virtual bool running() const = 0;
    virtual std::optional<int> round_trip_ms(PeerId peer) const = 0;
    // Sends what this tick queued, for transports that batch sends. Called once at the end of a tick.
    virtual void flush() {}
    // Packets dropped because they could not be sent, since the transport was made.
    virtual std::uint64_t send_failures() const { return 0; }
};

} // namespace gsscoop::core
