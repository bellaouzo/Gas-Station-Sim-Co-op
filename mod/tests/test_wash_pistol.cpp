#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/WashPistolSync.h"
#include "SessionLoopback.h"

#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

const Vec3 k_hand{100.f, 200.f, 150.f};
const Rot3 k_level{};

WashPistolMsg pistol(PlayerId sender, std::uint32_t seq, std::uint8_t flags)
{
    return WashPistolMsg{sender, 7, seq, 1.5, flags, 2, k_hand, k_level};
}

} // namespace

TEST(wash_pistol_first_look_sets_the_nozzle_and_maybe_the_spray)
{
    PistolLooks looks;
    const PistolChange idle = looks.apply(7, PistolLook{false, 0});
    CHECK(idle.nozzle && !idle.start && !idle.stop);
    const PistolChange spraying = looks.apply(8, PistolLook{true, 3});
    CHECK(spraying.nozzle && spraying.start && !spraying.stop);
}

TEST(wash_pistol_looks_change_only_on_a_difference)
{
    PistolLooks looks;
    looks.apply(7, PistolLook{false, 1});
    CHECK(!looks.apply(7, PistolLook{false, 1}).any());
    const PistolChange on = looks.apply(7, PistolLook{true, 1});
    CHECK(on.start && !on.stop && !on.nozzle);
    CHECK(looks.firing(7));
    CHECK(!looks.apply(7, PistolLook{true, 1}).any());
    const PistolChange swap = looks.apply(7, PistolLook{true, 2});
    CHECK(swap.nozzle && !swap.start && !swap.stop);
    const PistolChange off = looks.apply(7, PistolLook{false, 2});
    CHECK(off.stop && !off.start && !off.nozzle);
    CHECK(!looks.firing(7));
}

TEST(wash_pistol_forget_says_whether_it_sprayed)
{
    PistolLooks looks;
    looks.apply(7, PistolLook{true, 0});
    looks.apply(8, PistolLook{false, 0});
    CHECK(looks.forget(7));
    CHECK(!looks.forget(8));
    CHECK(!looks.forget(9));
    CHECK(looks.apply(7, PistolLook{true, 0}).start); // picked up again starts over
}

TEST(wash_pistol_holder_sends_changes_at_once_and_poses_at_most_per_interval)
{
    PistolStream s;
    const Vec3 moved{110.f, 200.f, 150.f};
    CHECK(!s.holds(7));
    CHECK(s.read(7, PistolLook{false, 0}, k_hand, k_level, 0.0, 0.05) == PistolSend::Change);
    CHECK(s.holds(7));
    CHECK(s.read(7, PistolLook{false, 0}, k_hand, k_level, 0.1, 0.05) == PistolSend::None); // still
    CHECK(s.read(7, PistolLook{false, 0}, moved, k_level, 0.12, 0.05) == PistolSend::Pose);
    CHECK(s.read(7, PistolLook{false, 0}, k_hand, k_level, 0.13, 0.05) == PistolSend::None);  // too soon
    CHECK(s.read(7, PistolLook{true, 0}, k_hand, k_level, 0.14, 0.05) == PistolSend::Change); // spray at once
    CHECK(s.read(7, PistolLook{true, 4}, k_hand, k_level, 0.15, 0.05) == PistolSend::Change); // nozzle
    CHECK(s.read(7, PistolLook{true, 4}, k_hand, k_level, 1.2, 0.05) == PistolSend::Pose);    // keepalive
    CHECK(s.drop(7));
    CHECK(!s.drop(7));
    CHECK(s.read(7, PistolLook{true, 4}, k_hand, k_level, 1.3, 0.05) == PistolSend::Change); // a new pickup
}

TEST(wash_pistol_message_round_trip_and_checks)
{
    const WashPistolMsg msg{
        3, 7, 77, 12.25, k_pistol_held | k_pistol_firing, 4, {1.f, -2.f, 3.5f}, {10.f, 20.f, -30.f}};
    const auto back = decode(encode(msg));
    CHECK(back.has_value());
    const auto* m = back ? std::get_if<WashPistolMsg>(&*back) : nullptr;
    CHECK(m != nullptr);
    if (m)
    {
        CHECK(m->sender == 3 && m->station == 7 && m->seq == 77 && m->time == 12.25);
        CHECK(m->held() && m->firing() && m->nozzle == 4);
        CHECK(m->pos.y == -2.f && m->rot.roll == -30.f);
    }
    CHECK(msg.valid());
    CHECK(pistol(2, 1, 0).valid()); // put down
    WashPistolMsg bad = msg;
    bad.station = k_no_entity;
    CHECK(!bad.valid());
    bad = msg;
    bad.seq = 0;
    CHECK(!bad.valid());
    bad = msg;
    bad.flags = k_pistol_firing; // spraying but not held
    CHECK(!bad.valid());
    bad = msg;
    bad.flags = 4;
    CHECK(!bad.valid());
    bad = msg;
    bad.nozzle = k_max_pistol_nozzles;
    CHECK(!bad.valid());
    bad = msg;
    bad.pos.z = 1e9f;
    CHECK(!bad.valid());
    CHECK(!decode(encode(bad)).has_value());
}

TEST(wash_pistol_session_routes_both_ways)
{
    Loopback lb;
    lb.connect("Ann");
    clear_all(lb, 1);
    lb.client(0).session.send_to_host_unreliable(pistol(9, 1, k_pistol_held));
    lb.client(0).session.send_to_host(pistol(9, 2, 0));
    lb.pump();
    const auto at_host = received_of<WashPistolMsg>(lb.host().events);
    CHECK_EQ(at_host.size(), std::size_t{2});
    CHECK(at_host.size() == 2 && at_host[0].from == 2 && at_host[1].from == 2); // not the sender it claimed
    CHECK(at_host.size() == 2 && at_host[0].msg.held() && !at_host[1].msg.held());

    lb.host().session.broadcast(pistol(k_host_player, 3, k_pistol_held | k_pistol_firing));
    lb.pump();
    const auto at_client = received_of<WashPistolMsg>(lb.client(0).events);
    CHECK(at_client.size() == 1 && at_client[0].msg.sender == k_host_player && at_client[0].msg.firing());
}
