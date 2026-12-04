#include "Check.h"
#include "SessionLoopback.h"

#include "core/protocol/Protocol.h"
#include "core/sync/NozzleTable.h"

#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

const Vec3 k_hand{100.f, 200.f, 150.f};
const Rot3 k_level{};

NozzlePoseMsg pose(PlayerId sender, NetId station, std::uint32_t seq, bool held)
{
    return NozzlePoseMsg{sender, station, seq, 1.5, held, k_hand, k_level};
}

} // namespace

TEST(nozzle_stream_takes_and_releases)
{
    NozzleTable t;
    CHECK(t.receive(4, 2, 1, true, 0.0) == NozzleVerdict::Moved);
    CHECK_EQ(t.holder(4), PlayerId{2});
    CHECK(t.receive(4, 2, 2, true, 0.1) == NozzleVerdict::Moved);
    CHECK(t.receive(4, 3, 1, false, 0.1) == NozzleVerdict::Ignored);  // not the holder
    CHECK(t.receive(4, 2, 3, false, 0.2) == NozzleVerdict::Released);
    CHECK_EQ(t.holder(4), k_no_player);
    CHECK(t.receive(4, 2, 4, false, 0.3) == NozzleVerdict::Ignored);  // already back
}

TEST(nozzle_late_pose_after_release_is_ignored)
{
    NozzleTable t;
    t.receive(4, 2, 5, true, 0.0);
    CHECK(t.receive(4, 2, 7, false, 0.1) == NozzleVerdict::Released);
    CHECK(t.receive(4, 2, 6, true, 0.2) == NozzleVerdict::Ignored);
    CHECK(t.receive(4, 2, 7, true, 0.2) == NozzleVerdict::Ignored);
    CHECK_EQ(t.holder(4), k_no_player);
    CHECK(t.receive(4, 2, 8, true, 0.3) == NozzleVerdict::Moved);  // picked up again
}

TEST(nozzle_another_players_pickup_takes_over)
{
    NozzleTable t;
    t.receive(4, 2, 10, true, 0.0);
    t.receive(4, 2, 11, false, 0.1);
    CHECK(t.receive(4, 3, 1, true, 0.2) == NozzleVerdict::Moved);  // own sequence numbers
    CHECK_EQ(t.holder(4), PlayerId{3});
    CHECK(t.receive(4, 2, 9, true, 0.3) == NozzleVerdict::Ignored);  // the first holder's late pose
    CHECK_EQ(t.holder(4), PlayerId{3});
}

TEST(nozzle_quiet_holder_expires)
{
    NozzleTable t;
    t.receive(4, 2, 1, true, 0.0);
    t.receive(5, 3, 1, true, 3.0);
    CHECK(t.expire(3.0).empty());
    CHECK_EQ(t.expire(NozzleTable::k_quiet_for + 0.1), (std::vector<NetId>{4}));
    CHECK_EQ(t.holder(4), k_no_player);
    CHECK_EQ(t.holder(5), PlayerId{3});
}

TEST(nozzle_leaving_player_frees_its_nozzles)
{
    NozzleTable t;
    t.receive(4, 2, 8, true, 0.0);
    t.receive(5, 2, 9, true, 0.0);
    t.receive(6, 3, 1, true, 0.0);
    CHECK_EQ(t.drop_player(2), (std::vector<NetId>{4, 5}));
    CHECK_EQ(t.holder(6), PlayerId{3});
    CHECK(t.receive(4, 2, 1, true, 1.0) == NozzleVerdict::Moved);  // a new player with that id starts over
}

TEST(nozzle_bad_input_is_ignored)
{
    NozzleTable t;
    CHECK(t.receive(k_no_entity, 2, 1, true, 0.0) == NozzleVerdict::Ignored);
    CHECK(t.receive(4, k_no_player, 1, true, 0.0) == NozzleVerdict::Ignored);
}

TEST(nozzle_message_round_trip_and_checks)
{
    const NozzlePoseMsg msg{3, 4, 77, 12.25, true, {1.f, -2.f, 3.5f}, {10.f, 20.f, -30.f}};
    const auto back = decode(encode(msg));
    CHECK(back.has_value());
    const auto* m = back ? std::get_if<NozzlePoseMsg>(&*back) : nullptr;
    CHECK(m != nullptr);
    if (m)
    {
        CHECK(m->sender == 3 && m->station == 4 && m->seq == 77 && m->time == 12.25 && m->held);
        CHECK(m->pos.y == -2.f && m->rot.roll == -30.f);
    }
    CHECK(msg.valid());
    NozzlePoseMsg bad = msg;
    bad.station = k_no_entity;
    CHECK(!bad.valid());
    bad = msg;
    bad.seq = 0;
    CHECK(!bad.valid());
    bad = msg;
    bad.pos.z = 1e9f;
    CHECK(!bad.valid());
    CHECK(!decode(encode(bad)).has_value());
}

TEST(nozzle_session_routes_poses)
{
    Loopback lb;
    lb.connect("Ann");
    clear_all(lb, 1);
    lb.client(0).session.send_to_host_unreliable(pose(9, 4, 1, true));
    lb.client(0).session.send_to_host(pose(9, 4, 2, false));
    lb.pump();
    const auto at_host = received_of<NozzlePoseMsg>(lb.host().events);
    CHECK_EQ(at_host.size(), std::size_t{2});
    CHECK(at_host.size() == 2 && at_host[0].from == 2 && at_host[1].from == 2);  // not the sender it claimed
    CHECK(at_host.size() == 2 && at_host[0].msg.held && !at_host[1].msg.held);

    lb.host().session.broadcast_unreliable(pose(k_host_player, 4, 3, true));
    lb.pump();
    const auto at_client = received_of<NozzlePoseMsg>(lb.client(0).events);
    CHECK(at_client.size() == 1 && at_client[0].msg.sender == k_host_player && at_client[0].msg.station == 4);
}
