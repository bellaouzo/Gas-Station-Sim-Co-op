#include "Check.h"

#include "core/Bytes.h"
#include "core/sync/ServeClaims.h"

#include <map>
#include <set>
#include <vector>

using namespace gsscoop::core;

TEST(serve_args_round_trip)
{
    const auto start = decode_serve(encode_serve(ServeArgs{42, true}));
    CHECK(start.has_value());
    CHECK_EQ(start->station, NetId{42});
    CHECK(start->serving);
    const auto stop = decode_serve(encode_serve(ServeArgs{7, false}));
    CHECK(stop.has_value());
    CHECK(!stop->serving);
}

TEST(serve_args_reject_bad_input)
{
    CHECK(!decode_serve(encode_serve(ServeArgs{k_no_entity, true})).has_value());
    Bytes extra = encode_serve(ServeArgs{3, true});
    extra.push_back(0);
    CHECK(!decode_serve(extra).has_value());
    Bytes short_args = encode_serve(ServeArgs{3, true});
    short_args.pop_back();
    CHECK(!decode_serve(short_args).has_value());
    ByteWriter w;
    w.u32(3);
    w.u8(2);
    CHECK(!decode_serve(w.take()).has_value());
}

TEST(serve_claims_first_player_wins)
{
    ServeClaims claims;
    CHECK(claims.claim(2, 100, 10));
    CHECK(!claims.claim(3, 100, 10));
    CHECK(claims.claim(2, 100, 11));  // same player, other register
    CHECK_EQ(claims.find(100)->station, NetId{11});
    CHECK(!claims.release(3, 100));
    CHECK(claims.release(2, 100));
    CHECK(claims.find(100) == nullptr);
    CHECK(claims.claim(3, 100, 10));
}

TEST(serve_claims_release_all_frees_one_player)
{
    ServeClaims claims;
    claims.claim(2, 100, 10);
    claims.claim(3, 101, 11);
    claims.claim(2, 102, 12);
    const auto freed = claims.release_all(2);
    CHECK_EQ(freed, (std::vector<NetId>{100, 102}));
    CHECK(claims.find(101) != nullptr);
    claims.forget(101);
    CHECK(claims.all().empty());
}

TEST(serve_claims_may_finish)
{
    ServeClaims claims;
    CHECK(claims.may_finish(2, 100));
    claims.claim(2, 100, 10);
    CHECK(claims.may_finish(2, 100));
    CHECK(!claims.may_finish(3, 100));
    CHECK(claims.release(2, 100));
    CHECK(claims.may_finish(3, 100));
}

TEST(serve_tracker_starts_and_stops)
{
    ServeTracker t;
    t.update({{100, 10}}, {});
    auto changes = t.take();
    CHECK_EQ(changes.size(), std::size_t{1});
    CHECK(changes[0].serving && changes[0].customer == 100 && changes[0].station == 10);
    t.update({{100, 10}}, {});
    CHECK(t.take().empty());  // still serving: nothing new
    t.update({}, {});
    changes = t.take();
    CHECK_EQ(changes.size(), std::size_t{1});
    CHECK(!changes[0].serving && changes[0].customer == 100 && changes[0].station == 10);
}

TEST(serve_tracker_paid_needs_no_stop_and_no_restart)
{
    ServeTracker t;
    t.update({{100, 10}}, {});
    t.take();
    t.update({{100, 10}}, {100});  // paid while the minigame still shows
    CHECK(t.take().empty());
    t.update({}, {100});
    CHECK(t.take().empty());
    t.update({{100, 10}}, {100});
    CHECK(t.take().empty());
}

TEST(serve_tracker_clear_forgets_everything)
{
    ServeTracker t;
    t.update({{100, 10}, {101, 11}}, {});
    t.clear();
    CHECK(t.take().empty());
    t.update({}, {});
    CHECK(t.take().empty());  // no stop for what was forgotten
}
