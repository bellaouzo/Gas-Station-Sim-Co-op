#include "Check.h"
#include "core/LossModel.h"
#include "net/LossyTransport.h"
#include "StubTransport.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;
using gsscoop::net::LossyTransport;

namespace
{

Bytes number(std::uint32_t n)
{
    return Bytes{static_cast<std::uint8_t>(n)};
}

std::uint32_t number_of(const Bytes& b)
{
    return b[0];
}

} // namespace

namespace
{

struct Recording final : StubTransport
{
    void send(PeerId peer, Bytes data, Channel) override
    {
        log.push_back("send " + std::to_string(peer) + " " + std::to_string(number_of(data)));
    }
    void disconnect(PeerId peer) override { log.push_back("drop " + std::to_string(peer)); }
    void stop() override { log.push_back("stop"); }
    void flush() override { log.push_back("flush"); }
    std::vector<TransportEvent> poll() override { return std::exchange(events, {}); }

    std::vector<std::string> log;
    std::vector<TransportEvent> events;
};

} // namespace

TEST(lossy_transport_releases_on_flush_once_due)
{
    Recording inner;
    double now = 0.0;
    LossyTransport lossy(inner, LossPolicy{1, 0.1, 0.0, 0.0, 0.0}, [&] { return now; });
    lossy.send(5, number(1), Channel::Reliable);
    lossy.flush();
    CHECK_EQ(inner.log, std::vector<std::string>{"flush"});
    now = 0.1;
    lossy.flush();
    CHECK_EQ(inner.log, (std::vector<std::string>{"flush", "send 5 1", "flush"}));
}

TEST(lossy_transport_sends_held_packets_before_closing)
{
    Recording inner;
    LossyTransport lossy(inner, LossPolicy{1, 1.0, 0.0, 0.0, 0.0}, [] { return 0.0; });
    lossy.send(5, number(1), Channel::Reliable);
    lossy.send(6, number(2), Channel::Reliable);
    lossy.disconnect(5);
    CHECK_EQ(inner.log, (std::vector<std::string>{"send 5 1", "drop 5"}));
    lossy.stop();
    CHECK_EQ(inner.log, (std::vector<std::string>{"send 5 1", "drop 5", "send 6 2", "stop"}));
}

TEST(lossy_transport_forgets_a_peer_that_disconnected)
{
    Recording inner;
    double now = 0.0;
    LossyTransport lossy(inner, LossPolicy{1, 1.0, 0.0, 0.0, 0.0}, [&] { return now; });
    lossy.send(5, number(1), Channel::Reliable);
    inner.events.push_back({TransportEvent::Kind::Disconnected, 5, {}});
    CHECK_EQ(lossy.poll().size(), std::size_t{1});
    CHECK_EQ(lossy.held(), std::size_t{0});
    now = 2.0;
    lossy.flush();
    CHECK_EQ(inner.log, std::vector<std::string>{"flush"});
}
