#include "Check.h"
#include "core/Hash.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/session/RoomCode.h"
#include "core/sync/EntityTable.h"
#include "core/sync/StateDigest.h"

#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

using namespace gsscoop::core;
namespace part = gsscoop::core::digest_part;

namespace
{

StateDigest full_digest()
{
    return StateDigest{part::k_all, 1500.25f, 1440 * 3 + 600, 12, 0x1111, 0x2222, 0x3333, 900.f, 9, 0x4444};
}

const std::string k_food = "/Game/Blueprints/Items/Food/Food_1.Food_1_C";
const std::string k_drink = "/Game/Blueprints/Items/Drinks/Drink_2.Drink_2_C";

} // namespace

TEST(fnv1a_matches_the_published_vectors)
{
    CHECK_EQ(Fnv1a{}.value(), std::uint64_t{0xcbf29ce484222325ull});
    CHECK_EQ(Fnv1a{}.add("a").value(), std::uint64_t{0xaf63dc4c8601ec8cull});
    CHECK_EQ(Fnv1a{}.add("foobar").value(), std::uint64_t{0x85944171f73967e8ull});
    CHECK_EQ(Fnv1a{}.add("foo").add("bar").value(), Fnv1a{}.add("foobar").value());
    CHECK_EQ(Fnv1a{}.add_int(std::uint16_t{0x6261}).value(), Fnv1a{}.add("ab").value());
}

TEST(room_code_key_is_unchanged)
{
    // the value before the key moved onto Fnv1a; hosts and clients on older builds must still agree
    std::uint64_t old = 0xcbf29ce484222325ull;
    for (const char c : std::string("gsscoop-room:K7P2QX"))
    {
        old = (old ^ static_cast<std::uint8_t>(c)) * 0x100000001b3ull;
    }
    CHECK_EQ(room_code_key(" k7p2qx"), std::format("{:016x}", old));
}

TEST(digest_stock_ignores_empty_items_and_stores)
{
    const std::map<NetId, StockCounts> host{{4, {{k_food, 3}, {k_drink, 5}}}, {9, {}}};
    const std::map<NetId, StockCounts> client{{4, {{k_drink, 5}, {k_food, 3}, {"/Game/Old.Old_C", 0}}},
                                              {9, {{k_food, 0}}}};
    CHECK_EQ(digest_stock(host), digest_stock(client));
    CHECK_EQ(digest_stock({}), digest_stock({{7, {{k_food, 0}}}}));
}

TEST(digest_stock_sees_a_count_an_item_or_a_store_change)
{
    const std::map<NetId, StockCounts> base{{4, {{k_food, 3}}}, {5, {{k_drink, 1}}}};
    const std::uint32_t h = digest_stock(base);
    CHECK(h != digest_stock({{4, {{k_food, 4}}}, {5, {{k_drink, 1}}}}));
    CHECK(h != digest_stock({{4, {{k_drink, 3}}}, {5, {{k_drink, 1}}}}));
    CHECK(h != digest_stock({{4, {{k_food, 3}}}, {6, {{k_drink, 1}}}}));
    CHECK(h != digest_stock({{4, {{k_food, 3}, {k_drink, 1}}}}));
    CHECK_EQ(h, digest_stock(base));
}

TEST(digest_ids_ignores_order)
{
    CHECK_EQ(digest_ids({3, 1, 2}), digest_ids({1, 2, 3}));
    CHECK(digest_ids({1, 2, 3}) != digest_ids({1, 2, 4}));
    CHECK(digest_ids({1, 2}) != digest_ids({1, 2, 3}));
}

TEST(compare_finds_each_part)
{
    const StateDigest host = full_digest();
    CHECK_EQ(compare(host, host), std::uint8_t{0});

    StateDigest d = host;
    d.money += 5.f;
    CHECK_EQ(compare(host, d), part::k_money);
    d = host;
    d.entity_hash ^= 1;
    CHECK_EQ(compare(host, d), part::k_entities);
    d = host;
    d.entities += 1;
    CHECK_EQ(compare(host, d), part::k_entities);
    d = host;
    d.shelf_hash ^= 1;
    d.warehouse_hash ^= 1;
    CHECK_EQ(compare(host, d), static_cast<std::uint8_t>(part::k_shelves | part::k_warehouse));
    d = host;
    d.tank -= 50.f;
    CHECK_EQ(compare(host, d), part::k_tank);
    d = host;
    d.level_hash ^= 1;
    CHECK_EQ(compare(host, d), part::k_levels);
    d = host;
    d.levels += 1;
    CHECK_EQ(compare(host, d), part::k_levels);
}

TEST(compare_allows_what_updates_in_flight_explain)
{
    const StateDigest host = full_digest();
    StateDigest d = host;
    d.money += 0.01f;
    d.minutes -= 2;
    d.tank += 1.5f;
    CHECK_EQ(compare(host, d), std::uint8_t{0});
    d.money = host.money + 0.03f;
    CHECK_EQ(compare(host, d), part::k_money);
    d = host;
    d.minutes += 3;
    CHECK_EQ(compare(host, d), part::k_time);
    d.minutes = host.minutes - 3;
    CHECK_EQ(compare(host, d), part::k_time);
}

TEST(compare_only_looks_at_parts_both_sides_have)
{
    const StateDigest host = full_digest();
    StateDigest d{};
    d.parts = part::k_money;
    d.money = host.money;
    CHECK_EQ(compare(host, d), std::uint8_t{0});
    d.money = 0.f;
    CHECK_EQ(compare(host, d), part::k_money);
    StateDigest no_shelves = host;
    no_shelves.parts &= static_cast<std::uint8_t>(~part::k_shelves);
    StateDigest other = host;
    other.shelf_hash ^= 1;
    CHECK_EQ(compare(no_shelves, other), std::uint8_t{0});
}

TEST(tracker_needs_two_misses_in_a_row)
{
    DesyncTracker t;
    CHECK_EQ(t.observe(part::k_all, part::k_money).request, std::uint8_t{0});
    CHECK_EQ(t.observe(part::k_all, 0).request, std::uint8_t{0});
    CHECK_EQ(t.observe(part::k_all, part::k_money).request, std::uint8_t{0});
    CHECK_EQ(t.observe(part::k_all, part::k_money).request, part::k_money);
    // counted again from scratch after a request
    CHECK_EQ(t.observe(part::k_all, part::k_money).request, std::uint8_t{0});
    CHECK_EQ(t.observe(part::k_all, part::k_money).request, part::k_money);
}

TEST(tracker_keeps_strikes_over_a_skipped_check)
{
    DesyncTracker t;
    CHECK_EQ(t.observe(part::k_all, part::k_shelves).request, std::uint8_t{0});
    const std::uint8_t without_shelves = part::k_all & static_cast<std::uint8_t>(~part::k_shelves);
    CHECK_EQ(t.observe(without_shelves, 0).request, std::uint8_t{0});
    CHECK_EQ(t.observe(part::k_all, part::k_shelves).request, part::k_shelves);
}

TEST(tracker_gives_up_until_the_part_matches)
{
    DesyncTracker t;
    for (int i = 1; i < DesyncTracker::k_max_requests; ++i)
    {
        t.observe(part::k_all, part::k_tank);
        const auto r = t.observe(part::k_all, part::k_tank);
        CHECK_EQ(r.request, part::k_tank);
        CHECK_EQ(r.given_up, std::uint8_t{0});
    }
    t.observe(part::k_all, part::k_tank);
    const auto last = t.observe(part::k_all, part::k_tank);
    CHECK_EQ(last.request, part::k_tank);
    CHECK_EQ(last.given_up, part::k_tank);
    for (int i = 0; i < 300; ++i)
    {
        CHECK_EQ(t.observe(part::k_all, part::k_tank).request, std::uint8_t{0});
    }
    t.observe(part::k_all, 0);
    t.observe(part::k_all, part::k_tank);
    CHECK_EQ(t.observe(part::k_all, part::k_tank).request, part::k_tank);
}

TEST(resync_limiter_allows_one_per_interval_per_player)
{
    ResyncLimiter l;
    CHECK(l.allow(2, 100.0));
    CHECK(!l.allow(2, 110.0));
    CHECK(l.allow(3, 110.0));
    CHECK(!l.allow(2, 100.0 + ResyncLimiter::k_interval - 0.1));
    CHECK(l.allow(2, 100.0 + ResyncLimiter::k_interval));
    l.forget(3);
    CHECK(l.allow(3, 111.0));
}

TEST(part_names_lists_the_parts)
{
    CHECK_EQ(part_names(0), std::string());
    CHECK_EQ(part_names(part::k_money | part::k_shelves), std::string("money, shelves"));
    CHECK_EQ(part_names(part::k_tank), std::string("fuel tank"));
    CHECK_EQ(part_names(part::k_entities | part::k_levels), std::string("entities, sublevels"));
}

TEST(digest_messages_round_trip)
{
    const StateDigest d = full_digest();
    const auto decoded = decode(encode(StateDigestMsg{d}));
    CHECK(decoded.has_value());
    const auto* m = decoded ? std::get_if<StateDigestMsg>(&*decoded) : nullptr;
    CHECK(m != nullptr);
    if (m)
    {
        CHECK_EQ(m->digest.parts, d.parts);
        CHECK_EQ(m->digest.money, d.money);
        CHECK_EQ(m->digest.minutes, d.minutes);
        CHECK_EQ(m->digest.entities, d.entities);
        CHECK_EQ(m->digest.entity_hash, d.entity_hash);
        CHECK_EQ(m->digest.shelf_hash, d.shelf_hash);
        CHECK_EQ(m->digest.warehouse_hash, d.warehouse_hash);
        CHECK_EQ(m->digest.tank, d.tank);
        CHECK_EQ(m->digest.levels, d.levels);
        CHECK_EQ(m->digest.level_hash, d.level_hash);
    }
    const auto req = decode(encode(ResyncRequestMsg{part::k_warehouse}));
    const auto* r = req ? std::get_if<ResyncRequestMsg>(&*req) : nullptr;
    CHECK(r != nullptr && r->parts == part::k_warehouse);
    CHECK(direction_of<StateDigestMsg>() == Direction::ToClient);
    CHECK(direction_of<ResyncRequestMsg>() == Direction::ToHost);
}

TEST(digest_messages_reject_bad_values)
{
    CHECK(!(ResyncRequestMsg{0}).valid());
    CHECK((ResyncRequestMsg{part::k_levels}).valid());
    CHECK(!(ResyncRequestMsg{128}).valid());
    StateDigest d = full_digest();
    d.money = std::numeric_limits<float>::quiet_NaN();
    CHECK(!(StateDigestMsg{d}).valid());
    d = full_digest();
    d.parts = 128;
    CHECK(!(StateDigestMsg{d}).valid());
    CHECK(!decode(encode(ResyncRequestMsg{0})).has_value());
}

TEST(same_desc_compares_every_field)
{
    const EntityDesc a{EntityKind::Placed, "/Game/Shelf.Shelf_C", {1.f, 2.f, 3.f}};
    CHECK(same_desc(a, a));
    CHECK(!same_desc(a, EntityDesc{EntityKind::Path, a.key, a.pos}));
    CHECK(!same_desc(a, EntityDesc{a.kind, "/Game/Other.Other_C", a.pos}));
    CHECK(!same_desc(a, EntityDesc{a.kind, a.key, {1.f, 2.f, 3.5f}}));
}
