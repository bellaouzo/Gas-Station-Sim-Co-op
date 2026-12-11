#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/Session.h"
#include "core/sync/EntityTable.h"
#include "core/Version.h"
#include "StubTransport.h"

#include <string>
#include <utility>
#include <vector>

using namespace gsscoop::core;

namespace
{

class RecordingTransport final : public gsscoop::test::StubTransport
{
  public:
    void send(PeerId peer, Bytes data, Channel channel) override { sent.push_back({peer, std::move(data), channel}); }
    void disconnect(PeerId) override {}

    struct Sent
    {
        PeerId peer;
        Bytes data;
        Channel channel;
    };
    std::vector<Sent> sent;
};

TransportEvent connected(PeerId peer)
{
    return TransportEvent{TransportEvent::Kind::Connected, peer, {}};
}

TransportEvent received(PeerId peer, const Message& msg)
{
    return TransportEvent{TransportEvent::Kind::Received, peer, encode(msg)};
}

// what the client's registry does with an EntityBind
void client_bind(EntityTable& table, BindRun& run, NetId id)
{
    table.put(id, EntityDesc{EntityKind::Path, "/Game/X.X:PersistentLevel.A_" + std::to_string(id), {}});
    run.bound(id, table.size());
}

void client_binds(EntityTable& table, BindRun& run, const std::vector<NetId>& ids)
{
    for (const NetId id : ids)
    {
        client_bind(table, run, id);
    }
}

} // namespace

TEST(entity_table_allocates_from_one_and_binds_both_ways)
{
    EntityTable t;
    const NetId a = t.allocate();
    const NetId b = t.allocate();
    CHECK_EQ(a, NetId{1});
    CHECK_EQ(b, NetId{2});
    t.put(a, EntityDesc{EntityKind::Path, "/Game/Map.Map:PersistentLevel.FuelStation_Bp_2", {}});
    CHECK(t.bind(a, 0x1000));
    CHECK_EQ(t.id_of(0x1000), a);
    CHECK_EQ(*t.handle(a), EntityHandle{0x1000});
    CHECK(!t.bind(b, 0x2000)); // b has no descriptor yet
    CHECK_EQ(t.id_of(0x2000), k_no_entity);
}

TEST(entity_table_rebinding_a_handle_moves_it)
{
    EntityTable t;
    t.put(1, {});
    t.put(2, {});
    CHECK(t.bind(1, 0xA));
    CHECK(t.bind(2, 0xA));
    CHECK_EQ(t.id_of(0xA), NetId{2});
    CHECK(!t.handle(1).has_value());
    CHECK(t.bind(2, 0xB));
    CHECK_EQ(t.id_of(0xA), k_no_entity);
    CHECK_EQ(t.bound_count(), std::size_t{1});
}

TEST(entity_table_unbound_remove_and_clear)
{
    EntityTable t;
    t.put(5, {});
    t.put(9, {});
    t.bind(9, 0x9);
    CHECK_EQ(t.unbound(), std::vector<NetId>{5});
    t.unbind(9);
    CHECK_EQ(t.unbound().size(), std::size_t{2});
    t.remove(5);
    CHECK_EQ(t.ids(), std::vector<NetId>{9});
    CHECK_EQ(t.allocate(), NetId{10}); // put() keeps allocation above known ids
    t.clear();
    CHECK_EQ(t.size(), std::size_t{0});
    CHECK_EQ(t.allocate(), NetId{1});
}

TEST(entity_table_restreamed_actor_gets_a_fresh_id)
{
    // a sublevel's shelf is dropped when the level unloads; its replacement may reuse the address
    EntityTable t;
    const std::string key = "/Game/Maps/Sublevels/Garage_Levels/Garage_lvl1.Garage_lvl1:PersistentLevel.StandMirror_2";
    const NetId first = t.allocate();
    t.put(first, EntityDesc{EntityKind::Path, key, {}});
    CHECK(t.bind(first, 0x40));
    t.allocate(); // something else registered meanwhile
    t.remove(first);
    CHECK_EQ(t.id_of(0x40), k_no_entity);
    CHECK(!t.desc(first));

    const NetId again = t.allocate();
    CHECK(again != first);
    t.put(again, EntityDesc{EntityKind::Path, key, {}});
    CHECK(t.bind(again, 0x40));
    CHECK_EQ(t.id_of(0x40), again);
    CHECK_EQ(t.ids(), std::vector<NetId>{again});
}

TEST(entity_match_picks_nearest_within_tolerance)
{
    const std::vector<Vec3> c{{0, 0, 0}, {100, 0, 0}, {3, 4, 0}};
    CHECK_EQ(*match_placed({2, 3, 0}, c, 10.f), std::size_t{2});
    CHECK_EQ(*match_placed({101, 0, 0}, c, 10.f), std::size_t{1});
    CHECK(!match_placed({50, 0, 0}, c, 10.f).has_value());
    CHECK(!match_placed({0, 0, 0}, std::vector<Vec3>{}, 10.f).has_value());
}

TEST(entity_messages_roundtrip_and_reject_bad_values)
{
    const EntityBindMsg bind{
        42, EntityKind::Placed, "/Game/Shelf/SmallStandFood_lvl1.SmallStandFood_lvl1_C", {1.5f, -2.f, 300.f}};
    const auto back = decode(encode(bind));
    CHECK(back.has_value());
    const auto* b = std::get_if<EntityBindMsg>(&*back);
    CHECK(b && b->id == 42 && b->kind == EntityKind::Placed && b->key == bind.key && b->pos.z == 300.f);

    const auto gone = decode(encode(EntityGoneMsg{7}));
    CHECK(gone && std::get_if<EntityGoneMsg>(&*gone) && std::get<EntityGoneMsg>(*gone).id == 7);

    CHECK(!decode(encode(EntityGoneMsg{k_no_entity})).has_value());
    Bytes bad = encode(bind);
    bad[5] = 9; // kind byte after the u8 type and u32 id
    CHECK(!decode(bad).has_value());
}

TEST(entity_session_host_targets_one_player_and_client_emits_events)
{
    RecordingTransport host_net;
    Session host(host_net, SessionConfig{Role::Host, "Host"});
    host.set_map("DemoMapka");
    host.handle(connected(11));
    host.handle(received(11, HelloMsg{k_protocol_version, "Bob", "DemoMapka", SessionConfig{}.identity}));
    host.handle(connected(12));
    host.handle(received(12, HelloMsg{k_protocol_version, "Amy", "DemoMapka", SessionConfig{}.identity}));
    host_net.sent.clear();

    host.send_to_player(2, EntityGoneMsg{3});
    CHECK_EQ(host_net.sent.size(), std::size_t{1});
    CHECK_EQ(host_net.sent[0].peer, PeerId{11});
    CHECK(host_net.sent[0].channel == Channel::Reliable);
    host_net.sent.clear();
    host.broadcast(EntityGoneMsg{3});
    CHECK_EQ(host_net.sent.size(), std::size_t{2});

    RecordingTransport client_net;
    Session client(client_net, SessionConfig{Role::Client, "Bob"});
    client.handle(connected(1));
    client.handle(received(1, EntityGoneMsg{5})); // before Welcome: ignored
    client.handle(received(1, WelcomeMsg{2, {PlayerInfo{1, "Host"}}}));
    client.take_events();
    client.handle(received(1, EntityBindMsg{5, EntityKind::Path, "/Game/X.X:PersistentLevel.A", {}}));
    client.handle(received(1, EntityGoneMsg{5}));
    const auto events = client.take_events();
    CHECK_EQ(events.size(), std::size_t{2});
    const auto* bound = std::get_if<ev::Received>(&events[0]);
    const auto* gone = std::get_if<ev::Received>(&events[1]);
    CHECK(bound && bound->from == k_host_player && std::holds_alternative<EntityBindMsg>(*bound->msg));
    CHECK(gone && std::holds_alternative<EntityGoneMsg>(*gone->msg));
    client.broadcast(EntityGoneMsg{1}); // clients can't broadcast
    CHECK(client_net.sent.size() == 1); // only the Hello
}

TEST(bind_run_drops_ids_the_host_no_longer_has)
{
    EntityTable table;
    BindRun run;
    client_binds(table, run, {1, 2, 3, 4, 5});
    run.finish(table.ids(), 5);
    // the host dropped 2 and 4 but the client never heard; 6 is new
    client_binds(table, run, {1, 3, 5, 6});
    const auto extra = run.finish(table.ids(), 4);
    CHECK(extra.has_value());
    CHECK_EQ(*extra, (std::vector<NetId>{2, 4}));
    table.put(4, EntityDesc{EntityKind::Placed, "/Game/Props/Pump.Pump_C", {}});
    CHECK_EQ(kinds_and_ids(table, *extra, 3), std::string("path 2, placed 4"));
    CHECK_EQ(kinds_and_ids(table, *extra, 1), std::string("path 2"));
}

TEST(bind_run_drops_nothing_when_the_sets_match)
{
    EntityTable table;
    BindRun run;
    client_binds(table, run, {3, 8, 20});
    client_binds(table, run, {3, 8, 20});
    const auto extra = run.finish(table.ids(), 3);
    CHECK(extra.has_value());
    CHECK(extra->empty());
}

TEST(bind_run_counts_only_the_last_binds)
{
    EntityTable table;
    BindRun run;
    client_binds(table, run, {1, 2, 3, 4});
    // live binds before the resync: 9 is still on the host, 7 is not
    client_binds(table, run, {7, 9});
    client_binds(table, run, {1, 2, 3, 4, 9});
    const auto extra = run.finish(table.ids(), 5);
    CHECK(extra.has_value());
    CHECK_EQ(*extra, std::vector<NetId>{7});
    CHECK(table.desc(9) != nullptr);
}

TEST(bind_run_drops_nothing_unless_the_run_is_whole)
{
    EntityTable table;
    BindRun run;
    client_binds(table, run, {1, 2, 3});
    CHECK(!run.finish(table.ids(), 4).has_value()); // fewer binds than the host sent
    client_binds(table, run, {9, 1, 2, 3});
    CHECK(!run.finish(table.ids(), 4).has_value()); // not ascending, so not one snapshot
    CHECK(!run.finish(table.ids(), 1).has_value()); // finish starts a new run
    client_binds(table, run, {1, 2, 3, 9});
    CHECK(run.finish(table.ids(), 4)->empty());
}

TEST(bind_run_keeps_a_long_session_bounded)
{
    EntityTable table;
    BindRun run;
    client_binds(table, run, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    for (int i = 0; i < 500; ++i)
    {
        client_bind(table, run, static_cast<NetId>(1 + i % 10));
    }
    client_binds(table, run, {1, 2, 3, 5, 6, 7, 8, 9, 10});
    const auto extra = run.finish(table.ids(), 9);
    CHECK(extra.has_value());
    CHECK_EQ(*extra, std::vector<NetId>{4});
}

TEST(entities_synced_roundtrips_to_clients_only)
{
    const auto back = decode(encode(EntitiesSyncedMsg{1234}));
    CHECK(back && std::get_if<EntitiesSyncedMsg>(&*back) && std::get<EntitiesSyncedMsg>(*back).count == 1234);
    CHECK(direction_of<EntitiesSyncedMsg>() == Direction::ToClient);
}
