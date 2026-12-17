#include "Check.h"
#include "core/Bytes.h"
#include "core/session/RoomCode.h"
#include "core/session/Session.h"
#include "core/Version.h"
#include "SessionLoopback.h"

#include <string>
#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

using Dlcs = std::vector<std::uint32_t>;

GameIdentity identity(std::uint32_t build, Dlcs dlcs = {}, std::string mod = k_mod_version)
{
    return GameIdentity{std::move(mod), build, std::move(dlcs)};
}

RejectReason rejected_for(Node& node)
{
    const auto rejected = events_of<ev::Rejected>(node.events);
    CHECK_EQ(rejected.size(), std::size_t{1});
    return rejected.empty() ? RejectReason{} : rejected[0].reason;
}

RejectMsg only_reject(const FakeTransport& transport)
{
    CHECK_EQ(transport.sent.size(), std::size_t{1});
    const auto msg = transport.sent.empty() ? std::nullopt : decode(transport.sent[0].data);
    const auto* reject = msg ? std::get_if<RejectMsg>(&*msg) : nullptr;
    CHECK(reject != nullptr);
    return reject ? *reject : RejectMsg{};
}

bool same_view(const PlayerView& v, PlayerId id, const std::string& name, std::optional<int> ping, bool local)
{
    return v.id == id && v.name == name && v.ping_ms == ping && v.is_local == local;
}

} // namespace

TEST(handshake_old_shaped_hello_still_gets_version_reject)
{
    for (const std::uint16_t version : {std::uint16_t{18}, std::uint16_t{k_protocol_version + 1}})
    {
        ByteWriter w;
        w.u8(static_cast<std::uint8_t>(MsgType::Hello));
        w.u16(version);
        w.str("Old");
        w.str("Station");
        if (version > k_protocol_version)
        {
            w.u32(0xDEADBEEF); // a later version may add anything
        }
        Node host(Role::Host, "Host", "Station");
        host.session.handle({Kind::Connected, 50, {}});
        host.session.handle({Kind::Received, 50, w.take()});
        const RejectMsg reject = only_reject(host.transport);
        CHECK_EQ(reject.reason, RejectReason::Version);
        CHECK(reject.message.find(std::to_string(version)) != std::string::npos);
        CHECK_EQ(host.transport.disconnects, std::vector<PeerId>{50});
    }
}

TEST(handshake_version_reject_says_who_is_older)
{
    for (const std::uint16_t version : {std::uint16_t{k_protocol_version - 1}, std::uint16_t{k_protocol_version + 1}})
    {
        const bool newer = version > k_protocol_version;
        Node host(Role::Host, "Host", "Station", identity(100, {}, "0.6.0-beta"));
        host.session.handle({Kind::Connected, 50, {}});
        host.session.handle({Kind::Received, 50, encode(HelloMsg{version, "Joiner", "Station"})});
        const RejectMsg reject = only_reject(host.transport);
        CHECK(reject.message.find(newer ? "host's GSSCoop is older" : "your GSSCoop is older") != std::string::npos);
        CHECK(reject.message.find("0.6.0-beta") != std::string::npos);
        host.collect();
        const auto refused = events_of<ev::VersionRefused>(host.events);
        CHECK(refused.size() == 1 && refused[0].joiner_newer == std::optional<bool>(newer));
    }
}

TEST(handshake_mod_version_reject_says_who_is_older)
{
    Node host(Role::Host, "Host", "Station", identity(100, {}, "0.5.0-beta"));
    host.session.handle({Kind::Connected, 50, {}});
    host.session.handle(
        {Kind::Received, 50, encode(HelloMsg{k_protocol_version, "J", "Station", identity(100, {}, "0.6.0")})});
    CHECK(only_reject(host.transport).message.find("the host needs to update") != std::string::npos);
    host.collect();
    const auto refused = events_of<ev::VersionRefused>(host.events);
    CHECK(refused.size() == 1 && refused[0].joiner_newer == std::optional<bool>(true));

    Node host2(Role::Host, "Host", "Station", identity(100, {}, "0.5.0-beta"));
    host2.session.handle({Kind::Connected, 50, {}});
    host2.session.handle(
        {Kind::Received, 50, encode(HelloMsg{k_protocol_version, "J", "Station", identity(100, {}, "dev")})});
    CHECK(only_reject(host2.transport).message.find("install the same version") != std::string::npos);
    host2.collect();
    const auto unknown = events_of<ev::VersionRefused>(host2.events);
    CHECK(unknown.size() == 1 && !unknown[0].joiner_newer.has_value());
}

TEST(handshake_room_code)
{
    Loopback lb("Station", SessionConfig{}.identity, "Pumps42");
    const auto wrong = lb.connect("Mallory", {}, SessionConfig{}.identity, "guess");
    CHECK_EQ(rejected_for(lb.client(wrong)), RejectReason::WrongRoom);
    const auto none = lb.connect("Nobody");
    CHECK_EQ(rejected_for(lb.client(none)), RejectReason::WrongRoom);
    const auto right = lb.connect("Alice", {}, SessionConfig{}.identity, "  pumps42 ");
    CHECK(lb.client(right).session.active());
    CHECK_EQ(events_of<ev::RemoteJoined>(lb.host().events).size(), std::size_t{1});
    CHECK(std::string(reject_reason_text(RejectReason::WrongRoom)) == "wrong room code");

    Loopback open;
    const auto any = open.connect("Bob", {}, SessionConfig{}.identity, "whatever");
    CHECK(open.client(any).session.active());
}

TEST(handshake_room_matches)
{
    CHECK(room_matches("", ""));
    CHECK(room_matches(" ", "anything"));
    CHECK(room_matches("AbC", "abc"));
    CHECK(room_matches("abc", "\tABC "));
    CHECK(!room_matches("abc", ""));
    CHECK(!room_matches("abc", "abcd"));
}

TEST(room_code_make_normalize_and_key)
{
    const std::string a = make_room_code(0);
    const std::string b = make_room_code(123456789);
    CHECK_EQ(a.size(), k_room_code_length);
    CHECK(a != b);
    for (const char c : b)
    {
        CHECK(k_room_code_alphabet.find(c) != std::string_view::npos);
    }
    CHECK_EQ(normalize_room_code("  k7p2qx\t"), std::string("K7P2QX"));
    CHECK_EQ(room_code_key("k7p2qx "), room_code_key("K7P2QX"));
    CHECK(room_code_key("K7P2QX") != room_code_key("K7P2QY"));
    CHECK_EQ(room_code_key("K7P2QX").size(), std::size_t{16});
    CHECK(room_code_key("K7P2QX").find("K7P2QX") == std::string::npos);
}

TEST(handshake_drops_connections_that_never_say_hello)
{
    Node host(Role::Host, "Host", "Station");
    host.session.handle({Kind::Connected, 50, {}});
    host.session.tick(100.0);
    host.session.tick(100.0 + k_hello_timeout - 0.5);
    CHECK(host.transport.disconnects.empty());
    host.session.tick(100.0 + k_hello_timeout + 0.5);
    CHECK_EQ(host.transport.disconnects, std::vector<PeerId>{50});
    CHECK_EQ(host.session.remote_count(), std::size_t{0});

    Loopback lb;
    lb.connect("Alice");
    lb.host().session.tick(0.0);
    lb.host().session.tick(1000.0);
    CHECK(lb.host().transport.disconnects.empty()); // players are never dropped this way
    CHECK_EQ(lb.host().session.remote_count(), std::size_t{1});
}

TEST(handshake_game_build_mismatch_rejects)
{
    Loopback lb("Station", identity(100));
    const auto a = lb.connect("Alice", {}, identity(101));
    CHECK_EQ(rejected_for(lb.client(a)), RejectReason::GameBuild);
    CHECK(!lb.client(a).session.active());
    CHECK_EQ(lb.host().session.remote_count(), std::size_t{0});
    CHECK(events_of<ev::RemoteJoined>(lb.host().events).empty());
}

TEST(handshake_game_build_reject_tells_the_host)
{
    Node host(Role::Host, "Host", "Station", identity(100));
    host.session.handle({Kind::Connected, 50, {}});
    host.session.handle({Kind::Received, 50, encode(HelloMsg{k_protocol_version, "Joiner", "Station", identity(101)})});
    CHECK_EQ(only_reject(host.transport).reason, RejectReason::GameBuild);
    host.collect();
    const auto refused = events_of<ev::BuildRefused>(host.events);
    CHECK_EQ(refused.size(), std::size_t{1});
    if (!refused.empty())
    {
        CHECK_EQ(refused[0].name, std::string("Joiner"));
        CHECK_EQ(refused[0].joiner_build, 101u);
        CHECK_EQ(refused[0].host_build, 100u);
    }
    CHECK(events_of<ev::VersionRefused>(host.events).empty());
}

TEST(handshake_unknown_game_build_is_not_a_reject)
{
    Loopback host_unknown("Station", identity(0));
    const auto a = host_unknown.connect("Alice", {}, identity(101));
    CHECK(host_unknown.client(a).session.active());

    Loopback client_unknown("Station", identity(100));
    const auto b = client_unknown.connect("Bob", {}, identity(0));
    CHECK(client_unknown.client(b).session.active());
}

TEST(handshake_mod_version_mismatch_rejects)
{
    Loopback lb("Station", identity(100));
    const auto a = lb.connect("Alice", {}, identity(100, {}, "0.0.9"));
    CHECK_EQ(rejected_for(lb.client(a)), RejectReason::ModVersion);
    CHECK(!lb.client(a).session.active());
}

TEST(handshake_build_checked_before_mod_and_map)
{
    Node host(Role::Host, "Host", "Station", identity(100));
    host.session.handle({Kind::Connected, 50, {}});
    HelloMsg hello{k_protocol_version, "Old", "Other", identity(7, {}, "9.9.9")};
    host.session.handle({Kind::Received, 50, encode(hello)});
    CHECK_EQ(only_reject(host.transport).reason, RejectReason::GameBuild);

    Node host2(Role::Host, "Host", "Station", identity(100));
    host2.session.handle({Kind::Connected, 50, {}});
    hello.identity.game_build = 100;
    host2.session.handle({Kind::Received, 50, encode(hello)});
    CHECK_EQ(only_reject(host2.transport).reason, RejectReason::ModVersion);
}

TEST(handshake_dlc_mismatch_admits_and_reports_both_sides)
{
    Loopback lb("Station", identity(100, {3, 1, 2}));
    const auto a = lb.connect("Alice", {}, identity(100, {4, 2, 2}));
    CHECK(lb.client(a).session.active());

    const auto at_host = events_of<ev::DlcMismatch>(lb.host().events);
    CHECK_EQ(at_host.size(), std::size_t{1});
    if (!at_host.empty())
    {
        CHECK_EQ(at_host[0].player, 2);
        CHECK_EQ(at_host[0].name, std::string("Alice"));
        CHECK_EQ(at_host[0].only_host, (Dlcs{1, 3}));
        CHECK_EQ(at_host[0].only_client, (Dlcs{4}));
    }
    const auto at_client = events_of<ev::DlcMismatch>(lb.client(a).events);
    CHECK_EQ(at_client.size(), std::size_t{1});
    if (!at_client.empty())
    {
        CHECK_EQ(at_client[0].player, k_host_player);
        CHECK_EQ(at_client[0].name, std::string("Host"));
        CHECK_EQ(at_client[0].only_host, (Dlcs{1, 3}));
        CHECK_EQ(at_client[0].only_client, (Dlcs{4}));
    }

    const auto b = lb.connect("Bob", {}, identity(100, {1, 2, 3}));
    CHECK(lb.client(b).session.active());
    CHECK(events_of<ev::DlcMismatch>(lb.client(b).events).empty());
    CHECK_EQ(events_of<ev::DlcMismatch>(lb.host().events).size(), std::size_t{1});
}

TEST(handshake_kick_drops_player_and_tells_everyone)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    clear_all(lb, 2);

    CHECK(lb.host().session.kick(2));
    lb.pump();
    CHECK_EQ(rejected_for(lb.client(0)), RejectReason::Kicked);
    CHECK(!lb.client(0).session.active());
    CHECK_EQ(events_of<ev::Ended>(lb.client(0).events).size(), std::size_t{1});
    CHECK(has_left(lb.host().events, 2));
    CHECK_EQ(events_of<ev::RemoteLeft>(lb.host().events).size(), std::size_t{1});
    CHECK(has_left(lb.client(1).events, 2));
    CHECK_EQ(lb.host().session.remote_count(), std::size_t{1});
    CHECK_EQ(lb.client(1).session.remote_count(), std::size_t{1});

    CHECK(!lb.host().session.kick(2));
    CHECK(!lb.host().session.kick(k_host_player));
    CHECK(!lb.client(1).session.kick(k_host_player));
}

TEST(handshake_players_on_host_and_client)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    lb.host().transport.rtt[Loopback::peer_of(0)] = 30;
    lb.host().transport.rtt[Loopback::peer_of(1)] = 45;
    lb.client(0).transport.rtt[k_host_peer] = 31;

    auto host = lb.host().session.players();
    CHECK_EQ(host.size(), std::size_t{3});
    if (host.size() == 3)
    {
        CHECK(same_view(host[0], 1, "Host", std::nullopt, true));
        CHECK(same_view(host[1], 2, "A", 30, false));
        CHECK(same_view(host[2], 3, "B", 45, false));
    }
    auto a = lb.client(0).session.players();
    CHECK_EQ(a.size(), std::size_t{3});
    if (a.size() == 3)
    {
        CHECK(same_view(a[0], 1, "Host", 31, false));
        CHECK(same_view(a[1], 2, "A", std::nullopt, true));
        CHECK(same_view(a[2], 3, "B", std::nullopt, false));
    }

    lb.drop(1);
    host = lb.host().session.players();
    CHECK(host.size() == 2 && host[1].id == 2);
    a = lb.client(0).session.players();
    CHECK(a.size() == 2 && a[0].id == 1 && a[1].id == 2);
    CHECK(lb.client(1).session.players().empty());
}

TEST(handshake_players_reads_pings_twice_a_second)
{
    Loopback lb;
    lb.connect("A");
    lb.host().transport.rtt[Loopback::peer_of(0)] = 30;
    lb.host().session.tick(10.0);
    CHECK(lb.host().session.players().size() == 2 && lb.host().session.players()[1].ping_ms == 30);

    // The transport is asked again only once the next reading is due.
    lb.host().transport.rtt[Loopback::peer_of(0)] = 80;
    lb.host().session.tick(10.2);
    CHECK(lb.host().session.players().size() == 2 && lb.host().session.players()[1].ping_ms == 30);
    lb.host().session.tick(10.0 + k_ping_interval);
    CHECK(lb.host().session.players().size() == 2 && lb.host().session.players()[1].ping_ms == 80);

    // A new player shows at once.
    lb.connect("B");
    CHECK_EQ(lb.host().session.players().size(), std::size_t{3});
}

TEST(handshake_reject_reason_text)
{
    CHECK_EQ(std::string(reject_reason_text(RejectReason::GameBuild)), std::string("different game version"));
    CHECK_EQ(std::string(reject_reason_text(RejectReason::ModVersion)), std::string("different mod version"));
    CHECK_EQ(std::string(reject_reason_text(RejectReason::Kicked)), std::string("kicked by host"));
    for (const auto reason :
         {RejectReason::Version, RejectReason::MapMismatch, RejectReason::Full, static_cast<RejectReason>(200)})
    {
        CHECK(std::string(reject_reason_text(reason)).size() > 3);
    }
}
