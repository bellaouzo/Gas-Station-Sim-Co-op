#include "Check.h"

#include "core/Bytes.h"
#include "core/sync/ServeClaims.h"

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
