#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/CustomerHit.h"
#include "core/sync/DennisSync.h"

#include <limits>
#include <string>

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
    const auto again = roster.add(0x2000, dennis(), ids);
    CHECK(again && again->id == 91);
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
