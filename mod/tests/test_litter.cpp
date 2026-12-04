#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/LitterSync.h"

#include <limits>
#include <map>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_cup = "/Game/Blueprints/Items/TrashItems/Trash_Cup_01.Trash_Cup_01_C";
const std::string k_feet = "/Game/Blueprints/Dirty/Dirty_Feet.Dirty_Feet_C";

LitterRecord at(const std::string& cls, float x, float y = 0.f)
{
    return LitterRecord{cls, Vec3{x, y, 0.f}, {}, {1.f, 1.f, 1.f}};
}

LitterSeen seen(EntityHandle h, const std::string& cls, float x, bool loose = true)
{
    return LitterSeen{h, at(cls, x), loose};
}

} // namespace

TEST(litter_match_pairs_nearest_of_the_same_class)
{
    std::map<NetId, LitterRecord> wanted{{1, at(k_cup, 0.f)}, {2, at(k_cup, 100.f)}, {3, at(k_feet, 0.f)}};
    const std::vector<LitterSeen> found{seen(10, k_cup, 95.f), seen(11, k_cup, 10.f), seen(12, k_feet, 300.f)};
    const auto m = match_litter(wanted, found, 50.f);
    CHECK_EQ(m.size(), std::size_t{2});
    std::map<NetId, EntityHandle> by_id;
    for (const auto& x : m)
    {
        by_id[x.id] = x.handle;
    }
    CHECK_EQ(by_id[1], EntityHandle{11});
    CHECK_EQ(by_id[2], EntityHandle{10});
    CHECK(!by_id.contains(3)); // too far away
}

TEST(litter_match_uses_each_actor_once)
{
    std::map<NetId, LitterRecord> wanted{{1, at(k_cup, 0.f)}, {2, at(k_cup, 5.f)}};
    const std::vector<LitterSeen> found{seen(10, k_cup, 4.f)};
    const auto m = match_litter(wanted, found, 50.f);
    CHECK_EQ(m.size(), std::size_t{1});
    CHECK_EQ(m.front().id, NetId{2});
}

TEST(litter_scan_finds_new_and_vanished_pieces)
{
    LitterSync s;
    s.put(1, at(k_cup, 0.f));
    s.bind(1, 10);
    s.put(2, at(k_feet, 5.f));
    s.bind(2, 11);
    const std::vector<LitterSeen> scan{seen(10, k_cup, 0.f), seen(12, k_cup, 50.f)};
    const auto gone = s.vanished(scan);
    CHECK_EQ(gone.size(), std::size_t{1});
    CHECK_EQ(gone.front(), NetId{2});
    const auto fresh = s.strangers(scan);
    CHECK_EQ(fresh.size(), std::size_t{1});
    CHECK_EQ(fresh.front().handle, EntityHandle{12});
}

TEST(litter_a_reused_address_is_a_new_piece)
{
    LitterSync s;
    s.put(1, at(k_cup, 0.f));
    s.bind(1, 10);
    const std::vector<LitterSeen> scan{seen(10, k_feet, 0.f)};
    const auto gone = s.vanished(scan);
    CHECK_EQ(gone.size(), std::size_t{1});
    s.remove(1);
    CHECK_EQ(s.strangers(scan).size(), std::size_t{1});
    CHECK_EQ(s.id_of(10), k_no_entity);
}

TEST(litter_unbound_lists_records_without_an_actor)
{
    LitterSync s;
    s.put(1, at(k_cup, 0.f));
    s.put(2, at(k_cup, 9.f));
    s.bind(2, 20);
    const auto u = s.unbound();
    CHECK_EQ(u.size(), std::size_t{1});
    CHECK(u.contains(1));
    // Binding a handle to another id moves it.
    s.bind(1, 20);
    CHECK_EQ(s.id_of(20), NetId{1});
    CHECK(!s.handle_of(2).has_value());
    s.remove(1);
    CHECK_EQ(s.id_of(20), k_no_entity);
    CHECK(s.find(1) == nullptr);
}

TEST(litter_strangers_wait_for_the_grace_and_come_back_once)
{
    LitterSync s;
    const std::vector<LitterSeen> strangers{seen(30, k_cup, 0.f)};
    CHECK(s.due(strangers, 10.0, 2.0).empty());
    CHECK(s.due(strangers, 11.0, 2.0).empty());
    CHECK_EQ(s.due(strangers, 12.0, 2.0).size(), std::size_t{1});
    CHECK(s.due(strangers, 13.0, 2.0).empty());
    // Gone from a scan, then back: the wait starts again.
    CHECK(s.due({}, 14.0, 2.0).empty());
    CHECK(s.due(strangers, 15.0, 2.0).empty());
    CHECK_EQ(s.due(strangers, 17.0, 2.0).size(), std::size_t{1});
}

TEST(litter_a_named_stranger_is_forgotten)
{
    LitterSync s;
    const std::vector<LitterSeen> strangers{seen(30, k_cup, 0.f)};
    s.due(strangers, 0.0, 2.0);
    s.put(5, at(k_cup, 0.f));
    s.bind(5, 30);
    CHECK(s.strangers(strangers).empty());
}

TEST(litter_tokens_carry_the_player_and_are_taken_once)
{
    LitterSync s;
    const std::uint32_t a = s.next_token(3);
    const std::uint32_t b = s.next_token(3);
    CHECK(a != b);
    CHECK_EQ(a >> 24, 3u);
    s.expect(a, 44);
    CHECK(!s.take_token(b).has_value());
    const auto h = s.take_token(a);
    CHECK(h.has_value() && *h == 44);
    CHECK(!s.take_token(a).has_value());
}

TEST(litter_messages_reject_bad_values)
{
    const Vec3 nan{std::numeric_limits<float>::quiet_NaN(), 0.f, 0.f};
    const Vec3 one{1.f, 1.f, 1.f};
    const auto spawn = [&](NetId id, const std::string& cls, Vec3 pos, Vec3 scale) {
        return LitterSpawnMsg{id, cls, pos, {}, scale, 0}.valid();
    };
    CHECK(!spawn(0, k_cup, {}, one));
    CHECK(!spawn(1, "", {}, one));
    CHECK(!spawn(1, k_cup, nan, one));
    CHECK(!spawn(1, k_cup, {}, Vec3{0.f, 1.f, 1.f}));
    CHECK(!spawn(1, k_cup, {}, Vec3{1.f, 1.f, 500.f}));
    CHECK(spawn(1, k_cup, {}, one));
    CHECK(!LitterGoneMsg{0}.valid());
    const auto announce = [&](std::uint32_t token) { return LitterAnnounceMsg{token, k_cup, {}, {}, one}.valid(); };
    CHECK(!announce(0));
    CHECK(announce(7));
}

TEST(litter_messages_go_the_right_way)
{
    CHECK(direction_of<LitterSpawnMsg>() == Direction::ToClient);
    CHECK(direction_of<LitterGoneMsg>() == Direction::ToClient);
    CHECK(direction_of<LitterSyncedMsg>() == Direction::ToClient);
    CHECK(direction_of<LitterAnnounceMsg>() == Direction::ToHost);
}

TEST(litter_spawn_round_trips)
{
    const LitterSpawnMsg in{9, k_cup, {1.f, 2.f, 3.f}, {0.f, 90.f, 0.f}, {2.f, 2.f, 1.f}, 0x03000001u};
    bool truncated = false;
    const Bytes wire = encode(Message{in}, truncated);
    CHECK(!truncated);
    const auto out = decode(wire);
    CHECK(out.has_value());
    const auto* msg = out ? std::get_if<LitterSpawnMsg>(&*out) : nullptr;
    CHECK(msg != nullptr);
    if (msg)
    {
        CHECK_EQ(msg->id, NetId{9});
        CHECK(msg->item_class == k_cup);
        CHECK_EQ(msg->scale.x, 2.f);
        CHECK_EQ(msg->token, 0x03000001u);
    }
}
