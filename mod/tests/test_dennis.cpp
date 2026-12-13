#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/CustomerHit.h"
#include "core/sync/DennisSync.h"

#include <limits>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_dennis = "/Game/Blueprints/AICharacters/CrazyChilds/Customer_Denis.Customer_Denis_C";

// std::function copies what it wraps, so the counter lives outside.
struct Ids
{
    NetId* next;
    NetId operator()() const { return (*next)++; }
};

DennisSpawnMsg dennis()
{
    DennisSpawnMsg s;
    s.pawn_class = k_dennis;
    s.pos = {1200.f, -300.f, 90.f};
    s.rot = {0.f, 45.f, 0.f};
    return s;
}

} // namespace

TEST(dennis_host_announces_a_pawn_once_and_forgets_it)
{
    DennisRoster roster;
    NetId next = 90;
    Ids ids{&next};
    const auto first = roster.add(0x1000, dennis(), ids);
    CHECK(first && first->id == 90 && first->pawn_class == k_dennis);
    CHECK(!roster.add(0x1000, dennis(), ids));
    CHECK(!roster.add(0, dennis(), ids));
    CHECK(roster.id_of(0x1000) == 90 && roster.size() == 1);
    CHECK(roster.handles().size() == 1);
    CHECK(roster.remove(0x1000) == 90);
    CHECK(roster.remove(0x1000) == k_no_entity);
    CHECK(roster.size() == 0 && roster.id_of(0x1000) == k_no_entity);
}

TEST(dennis_host_gives_a_new_pawn_at_the_same_address_a_new_id)
{
    DennisRoster roster;
    NetId next = 90;
    Ids ids{&next};
    roster.add(0x2000, dennis(), ids);
    roster.remove(0x2000);
    roster.seen({});
    const auto again = roster.add(0x2000, dennis(), ids);
    CHECK(again && again->id == 91);
}

// A destroyed actor stays in the object array until garbage collection, so the scan can still find it.
TEST(dennis_host_keeps_a_gone_pawn_gone_while_the_scan_still_finds_it)
{
    DennisRoster roster;
    NetId next = 90;
    Ids ids{&next};
    const auto first = roster.add(0x3000, dennis(), ids);
    CHECK(first && first->id == 90);
    CHECK(roster.remove(0x3000) == 90);
    for (int scan = 0; scan < 50; ++scan)
    {
        roster.seen({0x3000});
        CHECK(!roster.add(0x3000, dennis(), ids));
    }
    CHECK(next == 91 && roster.size() == 0);
    CHECK(roster.remove(0x3000) == k_no_entity);

    roster.seen({0x4000});
    const auto other = roster.add(0x4000, dennis(), ids);
    CHECK(other && other->id == 91);
    roster.seen({0x4000});
    const auto reused = roster.add(0x3000, dennis(), ids);
    CHECK(reused && reused->id == 92);
}

TEST(dennis_host_forgets_gone_pawns_when_cleared)
{
    DennisRoster roster;
    NetId next = 1;
    Ids ids{&next};
    roster.add(0x5000, dennis(), ids);
    roster.remove(0x5000);
    roster.clear();
    CHECK(roster.add(0x5000, dennis(), ids));
}

TEST(dennis_client_mirrors_spawn_and_gone)
{
    DennisRoster roster;
    DennisSpawnMsg s = dennis();
    s.id = 12;
    CHECK(roster.on_spawn(s));
    CHECK(!roster.on_spawn(s));
    CHECK(roster.find(12) && roster.find(12)->pos.x == 1200.f);
    CHECK(!roster.on_gone(13));
    CHECK(roster.on_gone(12));
    CHECK(!roster.find(12));
    CHECK(!roster.on_spawn(DennisSpawnMsg{}));
}

TEST(dennis_client_never_brings_back_one_that_left)
{
    DennisRoster roster;
    DennisSpawnMsg s = dennis();
    s.id = 746;
    CHECK(roster.on_spawn(s));
    CHECK(roster.on_gone(746));
    CHECK(!roster.on_spawn(s));
    CHECK(!roster.find(746) && roster.size() == 0);
    CHECK(!roster.on_gone(746));

    s.id = 747;
    CHECK(roster.on_spawn(s));
    roster.clear();
    s.id = 746;
    CHECK(roster.on_spawn(s));
}

TEST(dennis_client_keeps_the_latest_gone_ids)
{
    DennisRoster roster;
    DennisSpawnMsg s = dennis();
    for (NetId id = 1; id <= k_dennis_gone_kept + 10; ++id)
    {
        s.id = id;
        CHECK(roster.on_spawn(s));
        CHECK(roster.on_gone(id));
    }
    s.id = k_dennis_gone_kept + 10;
    CHECK(!roster.on_spawn(s));
    s.id = 11;
    CHECK(!roster.on_spawn(s));
}

TEST(dennis_arrival_laugh_goes_to_the_next_dennis_once)
{
    const std::string laugh = "/Game/Audio/VoiceOver/Dennis/Laughter/DennisLaughter_Cue.DennisLaughter_Cue";
    DennisArrival arrival;
    CHECK(!arrival.take(5.0));
    arrival.laughed(laugh, 10.0);
    const auto first = arrival.take(10.9);
    CHECK(first && *first == laugh);
    CHECK(!arrival.take(11.0));

    arrival.laughed(laugh, 20.0);
    CHECK(!arrival.take(20.0 + k_dennis_laugh_wait + 0.1));
    CHECK(!arrival.take(20.0 + k_dennis_laugh_wait + 0.2));
}

TEST(dennis_lines_wait_for_the_replica)
{
    DennisLines lines;
    const DennisSoundMsg laugh{5, "/Game/A.A", true, true};
    const DennisSoundMsg other{6, "/Game/B.B", false, false};
    lines.hold(laugh, 1.0);
    lines.hold(other, 1.0);
    CHECK(lines.take(7, 1.5).empty() && lines.size() == 2);
    const auto played = lines.take(5, 1.5);
    CHECK(played.size() == 1 && played[0].sound == "/Game/A.A" && played[0].on_pawn);
    CHECK(lines.take(5, 1.6).empty());
    CHECK(lines.take(6, 1.0 + k_dennis_sound_hold + 0.1).empty() && lines.size() == 0);

    lines.hold(laugh, 2.0);
    lines.drop(5);
    CHECK(lines.size() == 0);

    for (int i = 0; i < 10; ++i)
    {
        lines.hold(laugh, 3.0);
    }
    CHECK(lines.size() == k_dennis_sounds_held);
    lines.clear();
    CHECK(lines.size() == 0);
}

TEST(dennis_gait_walks_and_holds_through_a_short_dip)
{
    DennisGait gait;
    CHECK(gait.update(0.f, 0.0) == k_path_idle);
    CHECK(gait.update(150.f, 1.0) == k_path_moving);
    CHECK(gait.update(0.f, 1.1) == k_path_moving);
    CHECK(gait.update(5.f, 1.0 + k_dennis_stop_delay - 0.01) == k_path_moving);
    CHECK(gait.update(0.f, 1.0 + k_dennis_stop_delay + 0.01) == k_path_idle);
    CHECK(gait.update(k_dennis_walk_speed, 2.0) == k_path_moving);
    gait.reset();
    CHECK(gait.update(0.f, 2.05) == k_path_idle);
}

TEST(dennis_messages_check_their_fields)
{
    DennisSpawnMsg s = dennis();
    CHECK(!s.valid());
    s.id = 4;
    CHECK(s.valid());
    s.pawn_class.clear();
    CHECK(!s.valid());
    s = dennis();
    s.id = 4;
    s.pos.x = std::numeric_limits<float>::infinity();
    CHECK(!s.valid());
    s = dennis();
    s.id = 4;
    s.rot.yaw = std::numeric_limits<float>::quiet_NaN();
    CHECK(!s.valid());

    CHECK(DennisGoneMsg{4}.valid());
    CHECK(!DennisGoneMsg{}.valid());

    DennisSoundMsg sound{4, "/Game/Audio/VoiceOver/Dennis/Laughter/DennisLaughter_Cue.DennisLaughter_Cue", false,
                         false};
    CHECK(sound.valid());
    sound.sound.assign(k_max_sound_path + 1, 'a');
    CHECK(!sound.valid());
    sound.sound.clear();
    CHECK(!sound.valid());
    const DennisSoundMsg no_id{0, "/Game/A.A", true, true};
    CHECK(!no_id.valid());
}

TEST(dennis_messages_round_trip)
{
    DennisSpawnMsg s = dennis();
    s.id = 77;
    const auto spawn = decode(encode(s));
    const auto* back = spawn ? std::get_if<DennisSpawnMsg>(&*spawn) : nullptr;
    CHECK(back && back->id == 77 && back->pawn_class == k_dennis && back->rot.yaw == 45.f);

    const DennisSoundMsg sound{77, "/Game/Audio/Dennis/Threats/D_IllBeBack_Cue.D_IllBeBack_Cue", true, true};
    const auto played = decode(encode(sound));
    const auto* heard = played ? std::get_if<DennisSoundMsg>(&*played) : nullptr;
    CHECK(heard && heard->sound == sound.sound && heard->interrupt && heard->on_pawn);
}

TEST(dennis_hit_uses_its_own_action_with_the_customer_hit_args)
{
    CHECK(k_action_hit_dennis == 162 && k_action_hit_dennis != k_action_hit_customer);
    const auto damage = decode_hit(encode_hit(25.f));
    CHECK(damage && *damage == 25.f);
}

TEST(dennis_bomb_aims_at_the_nearest_player_in_range)
{
    const DennisBombState still{{0.f, 0.f, 90.f}, 0.f, false, false};
    const std::vector<DennisBombPlayer> players{
        {2, {350.f, 0.f, 90.f}}, {3, {0.f, 200.f, 90.f}}, {4, {1000.f, 0.f, 90.f}}};
    CHECK(dennis_bomb_target(still, players) == PlayerId{3});
    CHECK(dennis_bomb_target(still, {{2, {k_dennis_bomb_range, 0.f, 90.f}}}) == PlayerId{2});
    CHECK(!dennis_bomb_target(still, {{2, {k_dennis_bomb_range + 1.f, 0.f, 90.f}}}));
    CHECK(!dennis_bomb_target(still, {{2, {0.f, 0.f, 90.f + k_dennis_bomb_range + 1.f}}}));
    CHECK(!dennis_bomb_target(still, {{k_no_player, {10.f, 0.f, 90.f}}}));
    CHECK(!dennis_bomb_target(still, {}));
}

TEST(dennis_bomb_keeps_the_games_rules)
{
    const std::vector<DennisBombPlayer> near{{2, {100.f, 0.f, 90.f}}};
    CHECK(!dennis_bomb_target({{0.f, 0.f, 90.f}, 0.f, true, false}, near));
    CHECK(!dennis_bomb_target({{0.f, 0.f, 90.f}, 0.f, false, true}, near));
    CHECK(!dennis_bomb_target({{0.f, 0.f, 90.f}, 0.5f, false, false}, near));
    CHECK(dennis_bomb_target({{0.f, 0.f, 90.f}, 0.f, false, false}, near) == PlayerId{2});
}
