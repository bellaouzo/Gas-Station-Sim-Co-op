#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/TrunkSync.h"

#include <limits>
#include <map>
#include <set>
#include <string>
#include <variant>

using namespace gsscoop::core;

namespace
{

const std::string k_chips = "/Game/Blueprints/Items/Food/Chips.Chips_C";
const std::string k_card = "/Game/Blueprints/Collectibles/Cards/Card_07.Card_07_C";

TrunkLootMsg trunk(NetId vehicle, float money = 4.6f)
{
    TrunkLootMsg t;
    t.vehicle = vehicle;
    t.mask_difficulty = 2;
    t.mask_picks = 3;
    t.lock_difficulty = 2;
    t.lock_picks = 3;
    t.locked = true;
    t.money = money;
    return t;
}

} // namespace

TEST(trunk_loot_goes_to_clients)
{
    CHECK(direction_of<TrunkLootMsg>() == Direction::ToClient);
}

TEST(trunk_loot_round_trips)
{
    TrunkLootMsg in = trunk(7);
    in.items = {TrunkItem{k_chips, 2}};
    in.cards = {TrunkItem{k_card, 1}};
    bool truncated = false;
    const Bytes wire = encode(Message{in}, truncated);
    CHECK(!truncated);
    const auto out = decode(wire);
    const auto* msg = out ? std::get_if<TrunkLootMsg>(&*out) : nullptr;
    CHECK(msg != nullptr);
    if (msg)
    {
        CHECK(*msg == in);
    }
}

TEST(trunk_loot_rejects_bad_values)
{
    CHECK(trunk(7).valid());
    CHECK(!trunk(k_no_entity).valid());
    CHECK(!trunk(7, -1.f).valid());
    CHECK(!trunk(7, std::numeric_limits<float>::quiet_NaN()).valid());
    CHECK(!trunk(7, k_max_trunk_money * 2.f).valid());
    TrunkLootMsg picks = trunk(7);
    picks.lock_picks = k_max_lock_value + 1;
    CHECK(!picks.valid());
    CHECK(!(TrunkItem{k_chips, 0}.valid()));
    CHECK(!(TrunkItem{"", 1}.valid()));
}

TEST(trunk_lock_args_round_trip)
{
    const auto lock = decode_trunk_lock(encode_trunk_lock(TrunkLock{2, false}));
    CHECK(lock.has_value());
    CHECK(lock && *lock == (TrunkLock{2, false}));
    CHECK(!decode_trunk_lock(encode_trunk_lock(TrunkLock{k_max_lock_value + 1, true})).has_value());
    Bytes extra = encode_trunk_lock(TrunkLock{1, true});
    extra.push_back(0);
    CHECK(!decode_trunk_lock(extra).has_value());
    Bytes bad_flag = encode_trunk_lock(TrunkLock{1, true});
    bad_flag.back() = 2;
    CHECK(!decode_trunk_lock(bad_flag).has_value());
}

TEST(trunk_fail_args_round_trip)
{
    CHECK(decode_trunk_fail(encode_trunk_fail(TrunkFail{true})) == TrunkFail{true});
    CHECK(decode_trunk_fail(encode_trunk_fail(TrunkFail{false})) == TrunkFail{false});
    CHECK(!decode_trunk_fail(Bytes{}).has_value());
    CHECK(!decode_trunk_fail(Bytes{2}).has_value());
    CHECK(!decode_trunk_fail(Bytes{1, 0}).has_value());
}

TEST(trunk_quit_args_round_trip)
{
    const TrunkFail quit{true, true};
    CHECK(encode_trunk_fail(quit) == Bytes{3});
    CHECK(encode_trunk_fail(TrunkFail{true}) == Bytes{1}); // a failure keeps its old byte
    CHECK(decode_trunk_fail(encode_trunk_fail(quit)) == quit);
    CHECK(!decode_trunk_fail(Bytes{2}).has_value()); // a quit that cleared nothing
    CHECK(!decode_trunk_fail(Bytes{4}).has_value());
    CHECK(!decode_trunk_fail(Bytes{3, 0}).has_value());
}

TEST(trunk_failure_takes_the_place_of_its_quit)
{
    TrunkFails queue;
    queue_fail(queue, 1, TrunkFail{true, true});
    queue_fail(queue, 2, TrunkFail{true, true});
    queue_fail(queue, 1, TrunkFail{false});
    CHECK(queue.size() == 2);
    CHECK(queue[0].first == 2 && queue[0].second == (TrunkFail{true, true}));
    CHECK(queue[1].first == 1 && queue[1].second == (TrunkFail{true, false})); // the quit had cleared the items
    queue_fail(queue, 3, TrunkFail{false});
    queue_fail(queue, 3, TrunkFail{false});
    CHECK(queue.size() == 4); // failures are never merged
}

TEST(trunk_client_knows_when_items_are_there_to_clear)
{
    TrunkClient client;
    CHECK(!client.has_items(1));
    client.on_state(trunk(1));
    CHECK(!client.has_items(1));
    TrunkLootMsg full = trunk(1);
    full.items = {TrunkItem{k_chips, 2}};
    client.on_state(full);
    CHECK(client.has_items(1)); // not written yet: the host still has them
    client.written(1);
    CHECK(client.has_items(1));
    client.on_state(emptied(full));
    CHECK(!client.has_items(1));
}

TEST(trunk_fail_sees_items_the_minigame_cleared)
{
    TrunkLootMsg host = trunk(1);
    host.items = {TrunkItem{k_chips, 2}};
    TrunkLootMsg replica = host;
    CHECK(!fail_of(host, replica).items_cleared); // the pick tool leaves the items
    replica.items.clear();
    CHECK(fail_of(host, replica).items_cleared);
    host.items.clear();
    CHECK(!fail_of(host, replica).items_cleared); // nothing was there to clear
}

TEST(trunk_lock_merge_only_uses_up)
{
    CHECK(merge_lock(TrunkLock{3, true}, TrunkLock{1, true}) == (TrunkLock{1, true}));
    CHECK(merge_lock(TrunkLock{1, true}, TrunkLock{3, true}) == (TrunkLock{1, true}));
    CHECK(merge_lock(TrunkLock{3, true}, TrunkLock{3, false}) == (TrunkLock{3, false}));
    CHECK(merge_lock(TrunkLock{3, false}, TrunkLock{3, true}) == (TrunkLock{3, false}));
}

TEST(trunk_has_loot)
{
    CHECK(has_loot(trunk(1)));
    CHECK(!has_loot(trunk(1, 0.f)));
    CHECK(!has_loot(trunk(1, 0.001f)));
    TrunkLootMsg items = trunk(1, 0.f);
    items.items = {TrunkItem{k_chips, 1}};
    CHECK(has_loot(items));
    TrunkLootMsg cards = trunk(1, 0.f);
    cards.cards = {TrunkItem{k_card, 1}};
    CHECK(has_loot(cards));
    CHECK(!has_loot(emptied(items)));
    CHECK(emptied(items).looted);
    CHECK_EQ(emptied(items).lock_picks, 3);
}

TEST(trunk_host_sends_changes_once)
{
    TrunkHost host;
    CHECK(host.observe(trunk(1)).has_value());
    CHECK(!host.observe(trunk(1)).has_value());
    TrunkLootMsg picked = trunk(1);
    picked.lock_picks = 2;
    CHECK(host.observe(picked).has_value());
    CHECK(host.observe(trunk(2)).has_value());
    CHECK_EQ(host.snapshot().size(), std::size_t{2});
    host.keep_only({2});
    CHECK_EQ(host.snapshot().size(), std::size_t{1});
    CHECK_EQ(host.snapshot().front().vehicle, NetId{2});
}

TEST(trunk_host_grants_each_trunk_once)
{
    TrunkHost host;
    host.observe(trunk(1));
    CHECK(host.grant(trunk(1)));
    CHECK(!host.grant(trunk(1)));
    CHECK(!host.grant(trunk(2, 0.f))); // nothing in it
    CHECK(host.grant(trunk(2)));
    host.mark_looted(3);
    CHECK(!host.grant(trunk(3)));
}

TEST(trunk_host_sends_a_looted_trunk_emptied)
{
    TrunkHost host;
    TrunkLootMsg full = trunk(1);
    full.items = {TrunkItem{k_chips, 2}};
    host.observe(full);
    host.mark_looted(1);
    // the game may leave the money in the trunk after its own loot
    const auto sent = host.observe(full);
    CHECK(sent.has_value());
    CHECK(sent && sent->looted && sent->items.empty() && sent->money == 0.f);
    CHECK(!host.observe(full).has_value());
    host.keep_only({});
    CHECK(!host.looted(1));
}

TEST(trunk_client_writes_each_state)
{
    TrunkClient client;
    client.on_state(trunk(1));
    CHECK(client.dirty(1));
    client.written(1);
    CHECK(!client.dirty(1));
    client.rewrite(1);
    CHECK(client.dirty(1));
    client.written(1);
    client.on_state(emptied(trunk(1)));
    CHECK(client.dirty(1));
    CHECK(client.find(1) && client.find(1)->looted);
    client.forget(1);
    CHECK(client.find(1) == nullptr);
    CHECK(!client.dirty(1));
}

TEST(trunk_client_reports_each_lock_change_once)
{
    TrunkClient client;
    client.on_state(trunk(1));
    CHECK(!client.lock_report(1, TrunkLock{2, true}).has_value()); // not written yet
    client.written(1);
    CHECK(!client.lock_report(1, TrunkLock{3, true}).has_value()); // the host's own
    const auto first = client.lock_report(1, TrunkLock{2, true});
    CHECK(first && *first == (TrunkLock{2, true}));
    CHECK(!client.lock_report(1, TrunkLock{2, true}).has_value());
    CHECK(client.lock_report(1, TrunkLock{1, true}).has_value());
    TrunkLootMsg merged = trunk(1);
    merged.lock_picks = 1;
    client.on_state(merged);
    client.written(1);
    CHECK(!client.lock_report(1, TrunkLock{1, true}).has_value());
}

TEST(trunk_client_asks_once_and_opens_once)
{
    TrunkClient client;
    CHECK(client.begin_ask(1));
    CHECK(!client.begin_ask(1));
    client.end_ask(1);
    CHECK(client.begin_ask(1));
    CHECK(!client.take_open(1));
    client.allow_open(1);
    CHECK(client.take_open(1));
    CHECK(!client.take_open(1));
    client.allow_open(2);
    client.clear();
    CHECK(!client.take_open(2));
    CHECK(client.begin_ask(1));
}

TEST(level_trunk_opens_once_even_when_empty)
{
    TrunkHost host;
    CHECK(host.grant_open(70));
    CHECK(!host.grant_open(70));
    CHECK(host.looted(70));
    CHECK(!host.grant_open(k_no_entity));
    host.mark_looted(71); // the host's own player opened it
    CHECK(!host.grant_open(71));
}

TEST(level_loot_round_trips)
{
    const std::string painting =
        "/Game/Blueprints/Buildings/A_Decoration/InDoorElements/Decorations_Wall/Decoration_DustBowlPainting."
        "Decoration_DustBowlPainting_C";
    const LevelLoot loot{{TrunkItem{painting, 1}, TrunkItem{k_chips, 3}}, {TrunkItem{k_card, 1}}};
    const auto back = decode_level_loot(encode_level_loot(loot));
    CHECK(back.has_value() && *back == loot);
    const auto empty = decode_level_loot(encode_level_loot(LevelLoot{}));
    CHECK(empty.has_value() && empty->items.empty() && empty->cards.empty());
}

TEST(level_loot_rejects_bad_bytes)
{
    Bytes bytes = encode_level_loot(LevelLoot{{TrunkItem{k_chips, 2}}, {}});
    Bytes padded = bytes;
    padded.push_back(0);
    CHECK(!decode_level_loot(padded).has_value());
    bytes.pop_back();
    CHECK(!decode_level_loot(bytes).has_value());
    CHECK(!decode_level_loot(encode_level_loot(LevelLoot{{TrunkItem{k_chips, 0}}, {}})).has_value());
    CHECK(!decode_level_loot(encode_level_loot(LevelLoot{{TrunkItem{"", 1}}, {}})).has_value());
    CHECK(!decode_level_loot(Bytes{}).has_value());
}

TEST(level_loot_takes_what_the_inventory_gained)
{
    const std::map<std::string, std::int32_t> before{{k_chips, 3}, {k_card, 1}};
    const std::map<std::string, std::int32_t> after{{k_chips, 5}, {k_card, 1}, {"/Game/P.P_C", 1}};
    const auto got = items_gained(before, after);
    CHECK(got.size() == 2);
    CHECK(got[0] == (TrunkItem{k_chips, 2}));
    CHECK(got[1] == (TrunkItem{"/Game/P.P_C", 1}));
    CHECK(items_gained(after, before).empty());
}
