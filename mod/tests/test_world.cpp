#include "Check.h"
#include "core/session/Session.h"
#include "core/session/WorldTransfer.h"
#include "platform/WorldSave.h"
#include "SessionLoopback.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>

using namespace gsscoop::core;
using namespace gsscoop::test;
namespace fs = std::filesystem;
namespace platform = gsscoop::platform;

namespace
{

Bytes pattern(std::size_t size)
{
    Bytes b(size);
    for (std::size_t i = 0; i < size; ++i)
    {
        b[i] = static_cast<std::uint8_t>(i * 31 + 7);
    }
    return b;
}

// A host and one client asking for the world, wired by hand: the Loopback only makes players.
struct Fetch
{
    explicit Fetch(std::string host_map = "DemoMapka", std::string host_room = {}, std::string client_room = {})
        : host(Role::Host, "Host", std::move(host_map), SessionConfig{}.identity, std::move(host_room)),
          client_session(client_transport, client_config(std::move(client_room)))
    {
        client_session.set_map("Menu_Map4");
        host.session.handle({Kind::Connected, k_first_peer, {}});
        client_session.handle({Kind::Connected, k_host_peer, {}});
        pump();
    }

    static SessionConfig client_config(std::string room = {})
    {
        SessionConfig c{Role::Client, "Friend"};
        c.fetch_world = true;
        c.room = std::move(room);
        return c;
    }

    void pump()
    {
        bool moved = true;
        while (moved)
        {
            moved = false;
            for (auto& s : std::exchange(host.transport.sent, {}))
            {
                client_session.handle({Kind::Received, k_host_peer, std::move(s.data)});
                moved = true;
            }
            for (auto& s : std::exchange(client_transport.sent, {}))
            {
                host.session.handle({Kind::Received, k_first_peer, std::move(s.data)});
                moved = true;
            }
        }
        host.collect();
        for (auto& e : client_session.take_events())
        {
            client_events.push_back(std::move(e));
        }
    }

    Node host;
    FakeTransport client_transport;
    Session client_session;
    std::vector<SessionEvent> client_events;
};

// One client's Hello reaching the host as peer; returns the client's events from the host's answer.
std::vector<SessionEvent> say_hello(Node& host, PeerId peer, bool fetch)
{
    FakeTransport t;
    SessionConfig config{Role::Client, "P" + std::to_string(peer)};
    config.fetch_world = fetch;
    Session client(t, config);
    client.set_map("DemoMapka");
    host.session.handle({Kind::Connected, peer, {}});
    client.handle({Kind::Connected, k_host_peer, {}});
    for (auto& s : t.sent)
    {
        host.session.handle({Kind::Received, peer, std::move(s.data)});
    }
    for (auto& s : std::exchange(host.transport.sent, {}))
    {
        if (s.peer == peer)
        {
            client.handle({Kind::Received, k_host_peer, std::move(s.data)});
        }
    }
    host.collect();
    return client.take_events();
}

struct SaveDir
{
    explicit SaveDir(const char* name) : dir(fs::temp_directory_path() / (std::string("gsscoop-world-") + name))
    {
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~SaveDir()
    {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    fs::path write(const std::string& name, const std::string& text) const
    {
        std::ofstream(dir / name, std::ios::binary) << text;
        return dir / name;
    }
    std::string read(const std::string& name) const
    {
        std::ifstream in(dir / name, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }
    fs::path dir;
};

} // namespace

TEST(world_crc32_matches_zlib)
{
    const std::string text = "123456789";
    CHECK_EQ(crc32(std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size())), 0xCBF43926u);
    CHECK_EQ(crc32({}), 0u);
}

TEST(world_sender_keeps_a_bounded_window)
{
    const auto data = std::make_shared<const Bytes>(pattern(k_world_window * 3 + 5));
    WorldSender sender(data);
    auto first = sender.start();
    std::uint32_t sent = 0;
    for (const auto& c : first)
    {
        CHECK_EQ(c.offset, sent);
        sent += static_cast<std::uint32_t>(c.data.size());
    }
    CHECK_EQ(sent, k_world_window);
    CHECK(sender.on_ack(0).empty());
    CHECK_EQ(sender.on_ack(sent + 999999).size(), first.size()); // never past what was sent
    CHECK(!sender.done());
}

TEST(world_receiver_checks_order_size_and_crc)
{
    const Bytes data = pattern(100);
    WorldReceiver r;
    CHECK(r.on_chunk(WorldChunkMsg{0, Bytes(data.begin(), data.begin() + 10)}) == WorldReceiver::Step::Bad);
    r.begin(WorldBeginMsg{100, crc32(data), "A_DM.sav", "DemoMapka"});
    CHECK(r.on_chunk(WorldChunkMsg{10, Bytes{1}}) == WorldReceiver::Step::Bad);
    CHECK(r.on_chunk(WorldChunkMsg{0, Bytes(data.begin(), data.begin() + 60)}) == WorldReceiver::Step::More);
    CHECK(r.on_chunk(WorldChunkMsg{60, Bytes(data.begin() + 60, data.end())}) == WorldReceiver::Step::Done);
    CHECK(r.take() == data);
    CHECK_EQ(r.received(), std::uint32_t{100});

    WorldReceiver bad;
    bad.begin(WorldBeginMsg{3, 12345, "A_DM.sav", "DemoMapka"});
    CHECK(bad.on_chunk(WorldChunkMsg{0, Bytes{1, 2, 3}}) == WorldReceiver::Step::Bad);
}

TEST(world_fetch_delivers_the_save_without_joining)
{
    Fetch f;
    const auto requests = take_of<ev::WorldRequested>(f.host);
    CHECK_EQ(requests.size(), std::size_t{1});
    CHECK(events_of<ev::RemoteJoined>(f.host.events).empty());
    CHECK(f.host.session.players().size() == 1); // only the host: a fetcher is not a player

    const Bytes save = pattern(k_world_window * 2 + 123);
    f.host.session.serve_world(requests[0].peer, std::make_shared<const Bytes>(save), "AutoSave12_DM.sav");
    f.pump();
    const auto got = events_of<ev::WorldReceived>(f.client_events);
    CHECK_EQ(got.size(), std::size_t{1});
    if (!got.empty())
    {
        CHECK(got[0].data == save);
        CHECK_EQ(got[0].file, std::string("AutoSave12_DM.sav"));
        CHECK_EQ(got[0].map, std::string("DemoMapka"));
    }
    CHECK(!f.client_session.active());
}

TEST(world_fetch_skips_the_map_check_but_not_the_version_checks)
{
    Fetch f("SomeOtherMap");
    CHECK_EQ(take_of<ev::WorldRequested>(f.host).size(), std::size_t{1});

    Node host(Role::Host, "Host", "DemoMapka", GameIdentity{"9.9.9", 0, {}});
    FakeTransport t;
    Session client(t, Fetch::client_config());
    host.session.handle({Kind::Connected, k_first_peer, {}});
    client.handle({Kind::Connected, k_host_peer, {}});
    for (auto& s : t.sent)
    {
        host.session.handle({Kind::Received, k_first_peer, s.data});
    }
    host.collect();
    CHECK(events_of<ev::WorldRequested>(host.events).empty());
    CHECK_EQ(host.transport.disconnects.size(), std::size_t{1});
}

TEST(world_fetch_needs_the_room_code)
{
    Fetch wrong("DemoMapka", "Pumps42", "nope");
    CHECK(events_of<ev::WorldRequested>(wrong.host.events).empty());
    const auto rejected = events_of<ev::Rejected>(wrong.client_events);
    CHECK(rejected.size() == 1 && rejected[0].reason == RejectReason::WrongRoom);

    Fetch right("DemoMapka", "Pumps42", "PUMPS42");
    CHECK_EQ(events_of<ev::WorldRequested>(right.host.events).size(), std::size_t{1});
}

TEST(world_fetch_refused_when_the_session_is_full)
{
    Node host(Role::Host, "Host", "DemoMapka");
    for (int i = 1; i < k_max_players; ++i)
    {
        CHECK_EQ(events_of<ev::Welcomed>(say_hello(host, 200 + i, false)).size(), std::size_t{1});
    }
    host.events.clear();
    const auto rejected = events_of<ev::Rejected>(say_hello(host, 300, true));
    CHECK(rejected.size() == 1 && rejected[0].reason == RejectReason::Full);
    CHECK(events_of<ev::WorldRequested>(host.events).empty());
    CHECK(!host.transport.disconnects.empty() && host.transport.disconnects.back() == 300);
}

TEST(world_fetch_does_not_hold_a_player_slot)
{
    Node host(Role::Host, "Host", "DemoMapka");
    for (int i = 2; i < k_max_players; ++i)
    {
        say_hello(host, 200 + i, false);
    }
    CHECK(events_of<ev::Rejected>(say_hello(host, 300, true)).empty());
    CHECK_EQ(events_of<ev::WorldRequested>(host.events).size(), std::size_t{1});

    // the fetch connection is still open when the same player joins on a new one
    const auto joined = say_hello(host, 301, false);
    CHECK_EQ(events_of<ev::Welcomed>(joined).size(), std::size_t{1});
    CHECK(events_of<ev::Rejected>(joined).empty());
    CHECK(host.session.players().size() == static_cast<std::size_t>(k_max_players));
}

TEST(world_stalled_fetch_is_dropped)
{
    Fetch f;
    const auto requests = take_of<ev::WorldRequested>(f.host);
    f.host.session.serve_world(requests.at(0).peer, std::make_shared<const Bytes>(Bytes(300000, 7)), "a.sav");
    f.host.transport.sent.clear(); // the client never acknowledges
    f.host.session.tick(10.0);
    f.host.session.tick(10.0 + k_world_stall_timeout - 1.0);
    CHECK(f.host.transport.disconnects.empty());
    f.host.session.tick(10.0 + k_world_stall_timeout + 1.0);
    CHECK_EQ(f.host.transport.disconnects.size(), std::size_t{1});
    CHECK_EQ(f.host.session.remote_count(), std::size_t{0});
}

TEST(world_stall_clock_starts_at_the_serve)
{
    Fetch f;
    const auto requests = take_of<ev::WorldRequested>(f.host);
    f.host.session.tick(10.0);
    // the host spends most of the timeout saving before it serves
    f.host.session.tick(10.0 + k_world_stall_timeout - 1.0);
    f.host.session.serve_world(requests.at(0).peer, std::make_shared<const Bytes>(Bytes(300000, 7)), "a.sav");
    f.host.transport.sent.clear();
    const double served = 10.0 + k_world_stall_timeout;
    f.host.session.tick(served);
    f.host.session.tick(served + k_world_stall_timeout - 1.0);
    CHECK(f.host.transport.disconnects.empty());
    f.host.session.tick(served + k_world_stall_timeout + 1.0);
    CHECK_EQ(f.host.transport.disconnects.size(), std::size_t{1});
}

TEST(world_refused_when_the_host_has_no_save)
{
    Fetch f;
    const auto requests = take_of<ev::WorldRequested>(f.host);
    f.host.session.refuse_world(requests.at(0).peer, "no save");
    f.pump();
    const auto rejected = events_of<ev::Rejected>(f.client_events);
    CHECK(rejected.size() == 1 && rejected[0].reason == RejectReason::NoWorld);
}

TEST(world_save_files_and_level_suffix)
{
    CHECK(platform::is_world_file("AutoSave12_DM.sav"));
    CHECK(platform::is_world_file("GameSave_5_DM.sav"));
    CHECK(!platform::is_world_file("SaveSlots.sav"));
    CHECK(!platform::is_world_file("GSS_Stats_0.sav"));
    CHECK_EQ(platform::level_suffix("AutoSave12_DM.sav"), std::string("DM"));
    CHECK_EQ(platform::level_suffix("NoSuffix.sav"), std::string());

    SaveDir d("files");
    CHECK(!platform::has_loadable_save(d.dir));
    d.write("AutoSave1_DM.sav", "x");
    CHECK(!platform::has_loadable_save(d.dir)); // no slot list
    d.write("SaveSlots.sav", "slots");
    CHECK(platform::has_loadable_save(d.dir));
}

TEST(world_pick_host_save)
{
    SaveDir d("pick");
    d.write("GameSave_5_DM.sav", "loaded");
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    d.write("AutoSave3_DM.sav", "other run");
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto loaded_at = fs::file_time_type::clock::now();

    // nothing written since the load: the slot that was loaded, however the game named it
    CHECK(platform::pick_host_save(d.dir, loaded_at, "GameSave_5_DM")->filename() == "GameSave_5_DM.sav");
    CHECK(platform::pick_host_save(d.dir, loaded_at, "C:\\x\\gamesave_5_dm.sav")->filename() == "GameSave_5_DM.sav");
    // a new game that hasn't saved: an older file is another world, so nothing
    CHECK(!platform::pick_host_save(d.dir, loaded_at, "").has_value());
    CHECK(!platform::pick_host_save(d.dir, loaded_at, "GameSave_9_DM").has_value());

    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    d.write("AutoSave4_DM.sav", "autosave of this world");
    CHECK(platform::pick_host_save(d.dir, loaded_at, "GameSave_5_DM")->filename() == "AutoSave4_DM.sav");
    CHECK(platform::pick_host_save(d.dir, loaded_at, "")->filename() == "AutoSave4_DM.sav");
    CHECK(!platform::pick_host_save(d.dir / "missing", loaded_at, "").has_value());
}

TEST(world_join_slot_is_the_hosts_file_when_it_is_a_world_save)
{
    CHECK_EQ(platform::join_slot_name("AutoSave12_DM.sav"), std::string("AutoSave12_DM"));
    CHECK_EQ(platform::join_slot_name("GameSave_5_DM.sav"), std::string("GameSave_5_DM"));
    CHECK_EQ(platform::join_slot_name("Odd_PI.sav"), std::string("AutoSave1_PI"));
    CHECK_EQ(platform::join_slot_name("SaveSlots.sav"), std::string("AutoSave1_DM"));
    CHECK_EQ(platform::join_slot_name("..\\AutoSave1_DM.sav"), std::string("AutoSave1_DM"));
    CHECK_EQ(platform::join_slot_name("AutoSave..1_DM.sav"), std::string("AutoSave1_DM"));
    CHECK_EQ(platform::join_slot_name(""), std::string("AutoSave1_DM"));
}

TEST(world_write_host_save_as_its_slot_and_over_the_same_level)
{
    SaveDir d("write");
    d.write("SaveSlots.sav", "slots");
    d.write("AutoSave1_DM.sav", "mine 1");
    d.write("GameSave_2_DM.sav", "mine 2");
    d.write("AutoSave1_PI.sav", "island");
    const std::string host = "host world";
    const auto data = std::span(reinterpret_cast<const std::uint8_t*>(host.data()), host.size());

    const auto written = platform::write_host_save(d.dir, data, "AutoSave12_DM.sav");
    CHECK(written.error.empty());
    CHECK_EQ(written.slot, std::string("AutoSave12_DM"));
    CHECK_EQ(written.files, 3);
    CHECK_EQ(d.read("AutoSave12_DM.sav"), host);
    CHECK_EQ(d.read("AutoSave1_DM.sav"), host);
    CHECK_EQ(d.read("GameSave_2_DM.sav"), host);
    CHECK_EQ(d.read("AutoSave1_PI.sav"), std::string("island"));
    CHECK_EQ(d.read("SaveSlots.sav"), std::string("slots"));

    // the slot already there is written once
    CHECK_EQ(platform::write_host_save(d.dir, data, "AutoSave1_DM.sav").files, 3);
    CHECK_EQ(platform::read_save(d.dir / "AutoSave1_DM.sav", 1000).size(), host.size());
    CHECK(platform::read_save(d.dir / "AutoSave1_DM.sav", 3).empty());
}

TEST(world_write_host_save_without_saves_of_your_own)
{
    SaveDir d("fresh");
    fs::remove_all(d.dir); // a player who never saved may not even have the folder
    const std::string host = "host world";
    const auto data = std::span(reinterpret_cast<const std::uint8_t*>(host.data()), host.size());
    const auto written = platform::write_host_save(d.dir, data, "AutoSave3_DM.sav");
    CHECK(written.error.empty());
    CHECK_EQ(written.files, 1);
    CHECK_EQ(d.read("AutoSave3_DM.sav"), host);
    CHECK(!platform::has_loadable_save(d.dir)); // no slot list, so the menu's Continue is no fallback
}

TEST(world_hold_keeps_the_fetch_and_tells_the_client_why)
{
    Fetch f;
    const auto requests = take_of<ev::WorldRequested>(f.host);
    const PeerId peer = requests.at(0).peer;
    f.host.session.hold_world(peer, WorldWaitReason::Intro, 40);
    f.pump();
    const auto waits = events_of<ev::WorldWait>(f.client_events);
    CHECK_EQ(waits.size(), std::size_t{1});
    if (!waits.empty())
    {
        CHECK(waits[0].reason == WorldWaitReason::Intro);
        CHECK_EQ(waits[0].seconds, static_cast<std::uint16_t>(40));
        CHECK_EQ(waits[0].map, std::string("DemoMapka"));
    }
    // held past the stall timeout, with a notice every 5 s, the fetch stays
    for (double t = 10.0; t < 10.0 + 3 * k_world_stall_timeout; t += 5.0)
    {
        f.host.session.tick(t);
        f.host.session.hold_world(peer, WorldWaitReason::Intro, 10);
    }
    CHECK(f.host.transport.disconnects.empty());
    f.client_events.clear();
    f.host.session.serve_world(peer, std::make_shared<const Bytes>(pattern(5000)), "AutoSave1_DM.sav");
    f.pump();
    CHECK_EQ(events_of<ev::WorldReceived>(f.client_events).size(), std::size_t{1});
    // once the transfer runs, a late notice is not sent
    const auto sent = f.host.transport.sent.size();
    f.host.session.hold_world(peer, WorldWaitReason::Intro, 10);
    CHECK_EQ(f.host.transport.sent.size(), sent);
}

TEST(world_hold_is_only_for_fetchers)
{
    Node host(Role::Host, "Host", "DemoMapka");
    const auto answer = say_hello(host, k_first_peer, false);
    CHECK_EQ(events_of<ev::Welcomed>(answer).size(), std::size_t{1});
    host.transport.sent.clear();
    host.session.hold_world(k_first_peer, WorldWaitReason::Intro, 10);
    host.session.hold_world(k_first_peer + 7, WorldWaitReason::Intro, 10);
    CHECK(host.transport.sent.empty());
}
