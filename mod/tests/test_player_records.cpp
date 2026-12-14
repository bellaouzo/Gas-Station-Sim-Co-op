#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/PlayerRecord.h"
#include "core/session/Session.h"
#include "core/sync/ToolMenu.h"
#include "SessionLoopback.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

const std::string k_can = "/Game/Items/JerryCan_BP.JerryCan_BP_C";
const std::string k_broom = "/Game/Items/Broom_BP.Broom_BP_C";

PlayerRecord sample_record()
{
    PlayerRecord r;
    r.key = 76561198000000001ull;
    r.name = "Joel";
    r.pose = Pose{{100.f, -20.f, 90.f}, {0.f, 45.f, 0.f}, {1.f, 2.f, 3.f}};
    r.hold_tool(k_broom);
    r.hold_tool("/Game/Items/Hammer_BP.Hammer_BP_C");
    r.hold_tool(k_can);
    return r;
}

const HelloMsg* hello_in(const FakeTransport& net)
{
    static std::optional<Message> msg;
    msg = net.sent.empty() ? std::nullopt : decode(net.sent[0].data);
    return msg ? std::get_if<HelloMsg>(&*msg) : nullptr;
}

} // namespace

TEST(player_key_is_the_steam_id_or_made_from_the_name)
{
    CHECK_EQ(player_key(76561198000000001ull, "Joel"), 76561198000000001ull);
    const std::uint64_t joel = player_key(0, "Joel");
    CHECK(joel != 0 && (joel >> 63) == 1);
    CHECK_EQ(player_key(0, "Joel"), joel);
    CHECK(player_key(0, "Bob") != joel);
}

TEST(player_short_class_keeps_the_last_part)
{
    CHECK_EQ(short_class(k_can), std::string("JerryCan_BP_C"));
    CHECK_EQ(short_class("/Game/Items/Plain"), std::string("Plain"));
    CHECK_EQ(short_class("Plain"), std::string("Plain"));
}

TEST(player_record_lists_each_tool_once_and_tracks_the_one_in_hand)
{
    PlayerRecord r = sample_record();
    CHECK_EQ(r.tools.size(), std::size_t{3});
    CHECK_EQ(r.held_tool, k_can);
    r.hold_tool(k_broom);
    r.hold_tool({});
    CHECK_EQ(r.tools.size(), std::size_t{3});
    CHECK(r.held_tool.empty());
}

TEST(player_book_keeps_records_by_key_and_forgets_items_at_session_end)
{
    PlayerBook book;
    PlayerRecord& r = book.at(5, "A");
    r.items = {7, 8};
    CHECK_EQ(book.at(5, "A2").name, std::string("A2"));
    CHECK(book.find(5) != nullptr && book.find(6) == nullptr);
    book.end_session();
    CHECK(book.find(5)->items.empty());
    CHECK_EQ(book.find(5)->name, std::string("A2"));
    book.clear();
    CHECK(book.empty());
}

TEST(player_restore_carries_the_record)
{
    const PlayerRecord r = sample_record();
    const PlayerRestoreMsg msg = restore_msg(r, true, {9});
    CHECK(msg.rejoined && msg.has_pose);
    CHECK_EQ(msg.pos.x, 100.f);
    CHECK_EQ(msg.rot.yaw, 45.f);
    CHECK_EQ(msg.held_tool, k_can);
    CHECK_EQ(msg.tools.size(), std::size_t{3});
    CHECK(msg.items.size() == 1 && msg.items[0] == 9);
    CHECK(!restores_nothing(msg));
    CHECK(restores_nothing(restore_msg(PlayerRecord{}, false, {})));

    const auto back = decode(encode(msg));
    const auto* got = back ? std::get_if<PlayerRestoreMsg>(&*back) : nullptr;
    CHECK(got && got->tools == msg.tools && got->items == msg.items && got->held_tool == k_can);
    PlayerRestoreMsg bad = msg;
    bad.pos.x = 1e9f;
    CHECK(!decode(encode(bad)).has_value());
}

TEST(player_restore_log_line_names_what_comes_back)
{
    const PlayerRecord r = sample_record();
    CHECK_EQ(describe_restore(2, "Joel", restore_msg(r, true, {}), {}),
             std::string("player 2 'Joel' gets back its spot, 3 tools and the JerryCan_BP_C it held"));
    PlayerRecord no_tool = r;
    no_tool.hold_tool({});
    CHECK_EQ(describe_restore(3, "Bob", restore_msg(no_tool, false, {4}), {"/Game/Items/Cola.Cola_C"}),
             std::string("player 3 'Bob' gets back its spot, 3 tools and the Cola_C it held from an earlier visit "
                         "to this world"));
    PlayerRecord bare;
    bare.hold_tool(k_broom);
    bare.hold_tool({});
    CHECK_EQ(describe_restore(2, "A", restore_msg(bare, true, {}), {}), std::string("player 2 'A' gets back 1 tool"));
}

TEST(player_key_goes_in_a_play_hello_only)
{
    for (const bool fetch : {false, true})
    {
        FakeTransport net;
        SessionConfig config{Role::Client, "A"};
        config.fetch_world = fetch;
        config.player_key = 1234;
        Session client(net, config);
        client.handle({Kind::Connected, 1, {}});
        const HelloMsg* hello = hello_in(net);
        CHECK(hello != nullptr && hello->player_key == (fetch ? 0u : 1234u));
    }
}

TEST(player_key_is_known_to_the_host_while_the_player_is_in)
{
    FakeTransport net;
    Session host(net, SessionConfig{Role::Host, "Host"});
    host.set_map("Station");
    host.handle({Kind::Connected, 5, {}});
    HelloMsg hello{k_protocol_version, "A", "Station", SessionConfig{}.identity};
    hello.player_key = 0x8000000000000042ull;
    host.handle({Kind::Received, 5, encode(hello)});
    CHECK_EQ(host.player_key(2), 0x8000000000000042ull);
    CHECK_EQ(host.player_key(3), std::uint64_t{0});
    CHECK_EQ(host.player_key(k_no_player), std::uint64_t{0});
    host.handle({Kind::Disconnected, 5, {}, true});
    CHECK_EQ(host.player_key(2), std::uint64_t{0});
}

TEST(player_held_slot_says_when_it_expires)
{
    Loopback lb;
    lb.connect("A");
    lb.host().session.tick(10.0);
    lb.lose(0);
    lb.host().events.clear();
    lb.host().session.tick(10.0 + k_rejoin_grace - 1.0);
    lb.host().collect();
    CHECK(events_of<ev::SlotReleased>(lb.host().events).empty());
    lb.host().session.tick(10.0 + k_rejoin_grace + 1.0);
    lb.host().collect();
    const auto released = events_of<ev::SlotReleased>(lb.host().events);
    CHECK(released.size() == 1 && released[0].id == 2 && released[0].name == "A" &&
          released[0].why == ev::SlotEnd::Expired);
}

TEST(player_held_slot_says_when_it_is_given_up_or_kicked)
{
    Loopback lb;
    lb.connect("A");
    lb.connect("B");
    lb.connect("C");
    lb.host().session.tick(1.0);
    lb.lose(0);
    lb.host().session.tick(2.0);
    lb.lose(1);
    lb.host().events.clear();
    lb.connect("D");
    auto released = events_of<ev::SlotReleased>(lb.host().events);
    CHECK(released.size() == 1 && released[0].id == 2 && released[0].why == ev::SlotEnd::GivenUp);

    lb.host().events.clear();
    CHECK(lb.host().session.kick(3));
    lb.host().collect();
    released = events_of<ev::SlotReleased>(lb.host().events);
    CHECK(released.size() == 1 && released[0].id == 3 && released[0].name == "B" &&
          released[0].why == ev::SlotEnd::Kicked);
}

TEST(player_record_adds_up_cards_by_class)
{
    PlayerRecord r;
    r.add_cards({TrunkItem{"/Game/Cards/A.A_C", 1}, TrunkItem{"/Game/Cards/B.B_C", 2}});
    r.add_cards({TrunkItem{"/Game/Cards/A.A_C", 3}});
    CHECK_EQ(r.cards.size(), std::size_t{2});
    CHECK_EQ(r.cards[0].amount, 4);
    const PlayerRestoreMsg msg = restore_msg(r, false, {});
    CHECK(msg.cards == r.cards && !restores_nothing(msg));
    CHECK_EQ(describe_restore(2, "A", msg, {}),
             std::string("player 2 'A' gets back 6 trunk cards from an earlier visit to this world"));
    const auto back = decode(encode(msg));
    const auto* got = back ? std::get_if<PlayerRestoreMsg>(&*back) : nullptr;
    CHECK(got && got->cards == r.cards);
}

TEST(player_records_round_trip_through_the_save_file)
{
    PlayerBook book;
    PlayerRecord& joel = book.at(76561198000000001ull, "Joel\r\nTwo lines");
    joel = sample_record();
    joel.name = "Joel\nTwo";
    joel.items = {5};
    joel.add_cards({TrunkItem{"/Game/Cards/A.A_C", 2}});
    PlayerRecord& bob = book.at(player_key(0, "Bob"), "Bob");
    bob.hold_tool(k_broom);
    bob.hold_tool({});

    const auto back = parse_records(format_records(book));
    CHECK_EQ(back.size(), std::size_t{2});
    const PlayerRecord& j = back[0].key == joel.key ? back[0] : back[1];
    const PlayerRecord& b = back[0].key == joel.key ? back[1] : back[0];
    CHECK_EQ(j.name, std::string("Joel Two"));
    CHECK(j.pose && j.pose->pos.x == 100.f && j.pose->pos.y == -20.f && j.pose->rot.yaw == 45.f);
    CHECK_EQ(j.held_tool, k_can);
    CHECK(j.tools == joel.tools);
    CHECK(j.items.empty());
    CHECK(j.cards.size() == 1 && j.cards[0].amount == 2);
    CHECK_EQ(b.key, player_key(0, "Bob"));
    CHECK(!b.pose && b.held_tool.empty() && b.tools.size() == 1);

    PlayerBook loaded;
    loaded.at(9, "stale");
    loaded.load(back);
    CHECK(loaded.find(9) == nullptr && loaded.find(joel.key) != nullptr);
}

TEST(player_records_file_skips_what_it_cannot_read)
{
    const std::string text = "# comment\n"
                             "name=before any player\n"
                             "[player 0]\nname=no key\n"
                             "[player abc]\nname=bad key\n"
                             "[player 42]\r\n"
                             "name=Ok\r\n"
                             "pose=1 2 nope 0 0 0\n"
                             "tool=/Game/T.T_C\n"
                             "tool=/Game/T.T_C\n"
                             "card=/Game/C.C_C -1\n"
                             "card=/Game/C.C_C 2 extra\n"
                             "something=else\n"
                             "no equals sign\n";
    const auto back = parse_records(text);
    CHECK_EQ(back.size(), std::size_t{1});
    CHECK(back[0].key == 42 && back[0].name == "Ok" && !back[0].pose);
    CHECK(back[0].tools.size() == 1 && back[0].cards.empty());
    CHECK(parse_records("").empty());
}

TEST(player_tool_menu_slot_matches_the_spawn_tool_switch)
{
    CHECK(tool_menu_slot(k_can) == std::optional<std::uint8_t>(7));
    CHECK(tool_menu_slot("Broom_BP_C") == std::optional<std::uint8_t>(1));
    CHECK(tool_menu_slot("/Game/Blueprints/KeyItems/BigTrashBag_BP.BigTrashBag_BP_C") ==
          std::optional<std::uint8_t>(3));
    CHECK(tool_menu_slot("/Game/Blueprints/KeyItems/Picklock.Picklock_C") == std::optional<std::uint8_t>(5));
    CHECK(tool_menu_slot("/DLC006_CarJunkyard/Blueprints/Wrench/BP_Wrench.BP_Wrench_C") ==
          std::optional<std::uint8_t>(15));
    CHECK(!tool_menu_slot("/Game/Items/Cola.Cola_C"));
    CHECK(!tool_menu_slot(""));
}

TEST(player_can_fuel_goes_into_the_restore_and_the_file)
{
    PlayerRecord r;
    r.key = 7;
    r.name = "Sam";
    CHECK(restores_nothing(restore_msg(r, false, {})));
    r.can_fuel = 12.5f;
    const PlayerRestoreMsg msg = restore_msg(r, false, {});
    CHECK(msg.has_can_fuel && msg.can_fuel == 12.5f && !restores_nothing(msg));
    CHECK_EQ(describe_restore(2, "Sam", msg, {}),
             std::string("player 2 'Sam' gets back 12.5 fuel in its jerry can from an earlier visit to this world"));
    const auto back = decode(encode(msg));
    const auto* got = back ? std::get_if<PlayerRestoreMsg>(&*back) : nullptr;
    CHECK(got && got->has_can_fuel && got->can_fuel == 12.5f);
    PlayerRestoreMsg bad = msg;
    bad.can_fuel = -1.f;
    CHECK(!decode(encode(bad)).has_value());

    PlayerBook book;
    book.at(7, "Sam") = r;
    book.at(8, "Empty");
    const auto read = parse_records(format_records(book));
    CHECK(read.size() == 2 && read[0].can_fuel == 12.5f && !read[1].can_fuel);
    CHECK(!parse_records("[player 9]\ncan_fuel=-3\n")[0].can_fuel);
    CHECK(!parse_records("[player 9]\ncan_fuel=lots\n")[0].can_fuel);
}

TEST(player_can_fuel_action_args)
{
    CHECK(decode_can_fuel(encode_can_fuel(20.f)) == std::optional<float>(20.f));
    CHECK(!decode_can_fuel(encode_can_fuel(-0.5f)));
    CHECK(!decode_can_fuel(encode_can_fuel(std::nanf(""))));
    Bytes longer = encode_can_fuel(1.f);
    longer.push_back(0);
    CHECK(!decode_can_fuel(longer));
    CHECK(!decode_can_fuel({}));
}
