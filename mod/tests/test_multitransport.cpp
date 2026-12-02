#include "Check.h"
#include "StubTransport.h"

#include "net/MultiTransport.h"

#include <string>
#include <utility>
#include <vector>

using namespace gsscoop;
using core::Channel;
using core::PeerId;
using core::TransportEvent;
using Kind = core::TransportEvent::Kind;

namespace
{

class Scripted final : public test::StubTransport
{
  public:
    void send(PeerId peer, core::Bytes data, Channel) override { sent.emplace_back(peer, std::move(data)); }
    void disconnect(PeerId peer) override { dropped.push_back(peer); }
    std::vector<TransportEvent> poll() override { return std::exchange(next, {}); }
    void stop() override { stopped = true; }

    void queue(Kind kind, PeerId peer) { next.push_back(TransportEvent{kind, peer, {}, false}); }

    std::vector<TransportEvent> next;
    std::vector<std::pair<PeerId, core::Bytes>> sent;
    std::vector<PeerId> dropped;
    bool stopped{};
};

} // namespace

TEST(multitransport_gives_clashing_peers_their_own_ids)
{
    Scripted enet, steam;
    net::MultiTransport multi;
    multi.add(enet);
    multi.add(steam);
    enet.queue(Kind::Connected, 7);
    steam.queue(Kind::Connected, 7);

    const auto events = multi.poll();
    CHECK_EQ(events.size(), std::size_t{2});
    CHECK(events[0].peer != events[1].peer);
    CHECK(multi.source(events[0].peer) == &enet);
    CHECK(multi.source(events[1].peer) == &steam);

    multi.send(events[1].peer, core::Bytes{1, 2}, Channel::Reliable);
    CHECK(enet.sent.empty());
    CHECK_EQ(steam.sent.size(), std::size_t{1});
    CHECK_EQ(steam.sent[0].first, PeerId{7});
}

TEST(multitransport_routes_ping_disconnect_and_forgets_gone_peers)
{
    Scripted enet, steam;
    net::MultiTransport multi;
    multi.add(enet);
    multi.add(steam);
    steam.rtt[42] = 80;
    steam.queue(Kind::Connected, 42);
    const PeerId id = multi.poll().at(0).peer;

    CHECK_EQ(multi.round_trip_ms(id).value_or(-1), 80);
    multi.disconnect(id);
    CHECK_EQ(steam.dropped.size(), std::size_t{1});

    steam.queue(Kind::Disconnected, 42);
    const auto gone = multi.poll();
    CHECK_EQ(gone.size(), std::size_t{1});
    CHECK_EQ(gone[0].peer, id);
    CHECK(multi.source(id) == nullptr);
    CHECK(!multi.round_trip_ms(id).has_value());
}

TEST(multitransport_stops_every_inner_transport)
{
    Scripted enet, steam;
    net::MultiTransport multi;
    multi.add(enet);
    multi.add(steam);
    multi.stop();
    CHECK(enet.stopped);
    CHECK(steam.stopped);
}
