#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/TrunkSync.h"

#include <limits>
#include <set>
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
