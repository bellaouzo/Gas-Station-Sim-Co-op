#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/ElvisSync.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_elvis = "/Game/Blueprints/AICharacters/ElvisNew.ElvisNew_C";

struct Ids
{
    NetId* next;
    NetId operator()() const { return (*next)++; }
};

ElvisSpawnMsg elvis()
{
    ElvisSpawnMsg s;
    s.pawn_class = k_elvis;
    s.pos = {6423.f, 8579.f, -748.f};
    s.rot = {1.f, 1.f, 1.f};
    return s;
}

} // namespace

TEST(elvis_messages_check_their_fields)
{
    ElvisSpawnMsg s = elvis();
    s.id = 7;
    CHECK(s.valid());
    s.pawn_class.clear();
    CHECK(!s.valid());
    s = elvis();
    CHECK(!s.valid()); // no id
    CHECK(ElvisGoneMsg{7}.valid());
    CHECK(!ElvisGoneMsg{}.valid());
}

TEST(elvis_messages_round_trip)
{
    ElvisSpawnMsg s = elvis();
    s.id = 31;
    const auto back = decode(encode(s));
    CHECK(back && std::holds_alternative<ElvisSpawnMsg>(*back));
    const auto& got = std::get<ElvisSpawnMsg>(*back);
    CHECK(got.id == 31 && got.pawn_class == k_elvis && got.pos.x == 6423.f && got.rot.yaw == 1.f);
    const auto gone = decode(encode(ElvisGoneMsg{31}));
    CHECK(gone && std::get<ElvisGoneMsg>(*gone).id == 31);
}

// He fades out for a second before he is destroyed, and the scan still finds him then.
TEST(elvis_host_does_not_announce_a_fading_elvis_again)
{
    ElvisRoster roster;
    NetId next = 40;
    Ids ids{&next};
    const auto first = roster.add(0x5000, elvis(), ids);
    CHECK(first && first->id == 40);
    CHECK(roster.remove(0x5000) == 40); // MakeElvisAppear(false)
    for (int scan = 0; scan < 3; ++scan)
    {
        roster.seen({0x5000});
        CHECK(!roster.add(0x5000, elvis(), ids));
    }
    CHECK(roster.remove(0x5000) == k_no_entity); // destroyed: no second ElvisGone
    roster.seen({});
    const auto next_night = roster.add(0x5000, elvis(), ids);
    CHECK(next_night && next_night->id == 41);
}

TEST(elvis_client_ignores_a_spawn_after_its_gone)
{
    ElvisRoster roster;
    ElvisSpawnMsg s = elvis();
    s.id = 12;
    CHECK(roster.on_spawn(s));
    CHECK(!roster.on_spawn(s));
    CHECK(roster.on_gone(12));
    CHECK(!roster.on_gone(12));
    CHECK(!roster.on_spawn(s)); // a late spawn for one that left
    CHECK(roster.size() == 0);
}

TEST(elvis_client_fades_run_out_after_the_wait)
{
    ElvisFades fades;
    fades.start(3, 10.0);
    fades.start(4, 11.0);
    fades.start(k_no_entity, 10.0);
    fades.start(3, 12.0); // keeps the first start
    CHECK(fades.size() == 2 && fades.fading(3));
    CHECK(fades.overdue(12.9).empty());
    const auto first = fades.overdue(10.0 + k_elvis_fade_wait);
    CHECK(first.size() == 1 && first[0] == 3);
    fades.done(4);
    CHECK(fades.overdue(100.0).empty() && fades.size() == 0);
}

TEST(elvis_client_only_lets_the_host_fade_a_replica)
{
    // A replica's own walk ending
    CHECK(skip_elvis_appear(true, true, false, false));
    // the host's Elvis left
    CHECK(!skip_elvis_appear(true, true, false, true));
    // BeginPlay's fade in
    CHECK(!skip_elvis_appear(true, true, true, false));
    // an Elvis of this game's own, or not showing the host's
    CHECK(!skip_elvis_appear(true, false, false, false));
    CHECK(!skip_elvis_appear(false, true, false, false));
}
