#include "Check.h"
#include "core/session/Session.h"
#include "LossyLoopback.h"

#include <cstdint>
#include <set>
#include <string>
#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

constexpr std::uint32_t k_seeds[] = {1, 2, 3};

std::set<PlayerId> known_after(const std::vector<SessionEvent>& events)
{
    std::set<PlayerId> known;
    for (const auto& e : events)
    {
        if (const auto* j = std::get_if<ev::RemoteJoined>(&e))
        {
            known.insert(j->player.id);
        }
        else if (const auto* l = std::get_if<ev::RemoteLeft>(&e))
        {
            known.erase(l->id);
        }
    }
    return known;
}

std::set<PlayerId> transforms_from(const std::vector<SessionEvent>& events)
{
    std::set<PlayerId> ids;
    for (const auto& t : events_of<ev::RemoteTransform>(events))
    {
        ids.insert(t.transform.id);
    }
    return ids;
}

void send_poses(LossyLoopback& lb, const std::vector<std::size_t>& clients, int round)
{
    const float x = static_cast<float>(round);
    lb.host().session.send_local_pose(pose_at(x), round);
    for (const std::size_t i : clients)
    {
        lb.client(i).session.send_local_pose(pose_at(x), round);
    }
}

} // namespace

TEST(lossy_handshake_admits_everyone)
{
    for (const auto seed : k_seeds)
    {
        LossyLoopback lb(lossy_policy(seed));
        for (const char* name : {"A", "B", "C"})
        {
            lb.connect(name);
        }
        CHECK_EQ(lb.host().session.remote_count(), std::size_t{3});
        CHECK_EQ(known_after(lb.host().events), (std::set<PlayerId>{2, 3, 4}));
        for (std::size_t i = 0; i < 3; ++i)
        {
            Node& c = lb.client(i);
            const auto self = static_cast<PlayerId>(i + 2);
            CHECK(c.session.active());
            CHECK_EQ(c.session.local_id(), self);
            CHECK_EQ(c.session.remote_count(), std::size_t{3});
            std::set<PlayerId> others{1, 2, 3, 4};
            others.erase(self);
            CHECK_EQ(known_after(c.events), others);
            CHECK(events_of<ev::Ended>(c.events).empty());
        }
    }
}

TEST(lossy_poses_never_make_ghosts_when_a_player_leaves)
{
    for (const auto seed : k_seeds)
    {
        LossyLoopback lb(lossy_policy(seed));
        for (const char* name : {"A", "B", "C"})
        {
            lb.connect(name);
        }
        for (int round = 1; round <= 40; ++round)
        {
            if (round == 20)
            {
                lb.client(1).session.say_goodbye(LeaveReason::Quit); // B, id 3
            }
            send_poses(lb, round < 20 ? std::vector<std::size_t>{0, 1, 2} : std::vector<std::size_t>{0, 2}, round);
            lb.step();
        }
        lb.pump();

        CHECK(no_ghost_transforms(lb.host().events));
        CHECK_EQ(known_after(lb.host().events), (std::set<PlayerId>{2, 4}));
        CHECK_EQ(transforms_from(lb.host().events), (std::set<PlayerId>{2, 3, 4}));
        for (const std::size_t i : {std::size_t{0}, std::size_t{2}})
        {
            Node& c = lb.client(i);
            const auto self = static_cast<PlayerId>(i + 2);
            CHECK(no_ghost_transforms(c.events));
            CHECK(has_left(c.events, 3));
            std::set<PlayerId> others{1, 2, 4};
            others.erase(self);
            CHECK_EQ(known_after(c.events), others);
            CHECK(transforms_from(c.events).contains(k_host_player));
            CHECK(!transforms_from(c.events).contains(self));
            CHECK(events_of<ev::Ended>(c.events).empty());
        }
    }
}

TEST(lossy_joining_mid_stream_sees_no_ghosts)
{
    for (const auto seed : k_seeds)
    {
        LossyLoopback lb(lossy_policy(seed));
        lb.connect("A");
        std::vector<std::size_t> sending{0};
        for (int round = 1; round <= 40; ++round)
        {
            if (round == 10)
            {
                lb.open("B");
            }
            if (round > 10 && lb.client(1).session.active() && sending.size() == 1)
            {
                sending.push_back(1);
            }
            send_poses(lb, sending, round);
            lb.step();
        }
        lb.pump();

        CHECK(lb.client(1).session.active());
        for (Node* n : {&lb.host(), &lb.client(0), &lb.client(1)})
        {
            CHECK(no_ghost_transforms(n->events));
        }
        CHECK(transforms_from(lb.client(0).events).contains(3));
        CHECK_EQ(transforms_from(lb.client(1).events), (std::set<PlayerId>{1, 2}));
    }
}

TEST(lossy_reliable_state_arrives_once_and_in_order)
{
    for (const auto seed : k_seeds)
    {
        LossyLoopback lb(lossy_policy(seed));
        lb.connect("A");
        lb.connect("B");
        clear_all(lb, 2);
        for (int round = 1; round <= 30; ++round)
        {
            lb.host().session.broadcast(MoneyStateMsg{static_cast<float>(round)});
            lb.client(0).session.send_to_host(MoneyStateMsg{static_cast<float>(round)});
            send_poses(lb, {0, 1}, round);
            lb.step();
        }
        lb.pump();

        for (Node* n : {&lb.client(0), &lb.client(1), &lb.host()})
        {
            const auto got = received_of<MoneyStateMsg>(n->events);
            CHECK_EQ(got.size(), std::size_t{30});
            for (std::size_t k = 0; k < got.size(); ++k)
            {
                CHECK_EQ(got[k].msg.balance, static_cast<float>(k + 1));
            }
        }
    }
}

TEST(lossy_goodbye_from_host_ends_every_client_once)
{
    for (const auto seed : k_seeds)
    {
        LossyLoopback lb(lossy_policy(seed));
        lb.connect("A");
        lb.connect("B");
        for (int round = 1; round <= 10; ++round)
        {
            send_poses(lb, {0, 1}, round);
            lb.step();
        }
        lb.host().session.say_goodbye(LeaveReason::LeftWorld);
        for (int round = 11; round <= 15; ++round)
        {
            send_poses(lb, {0, 1}, round);
            lb.step();
        }
        lb.pump();
        for (std::size_t i = 0; i < 2; ++i)
        {
            Node& c = lb.client(i);
            const auto ended = events_of<ev::Ended>(c.events);
            CHECK(ended.size() == 1 && ended[0].reason == "the host left the game");
            CHECK(!c.session.active());
            CHECK_EQ(c.session.remote_count(), std::size_t{0});
            CHECK(no_ghost_transforms(c.events));
        }
    }
}

TEST(lossy_reject_and_kick_land_before_the_disconnect)
{
    for (const auto seed : k_seeds)
    {
        LossyLoopback lb(lossy_policy(seed));
        lb.connect("A");
        const auto wrong = lb.connect("Lost", "OtherMap");
        const auto rejected = events_of<ev::Rejected>(lb.client(wrong).events);
        CHECK(rejected.size() == 1 && rejected[0].reason == RejectReason::MapMismatch);
        CHECK_EQ(events_of<ev::Ended>(lb.client(wrong).events).size(), std::size_t{1});

        const auto b = lb.connect("B");
        const PlayerId b_id = lb.client(b).session.local_id();
        for (int round = 1; round <= 10; ++round)
        {
            if (round == 5)
            {
                CHECK(lb.host().session.kick(b_id));
            }
            send_poses(lb, round < 5 ? std::vector<std::size_t>{0, b} : std::vector<std::size_t>{0}, round);
            lb.step();
        }
        lb.pump();
        const auto kicked = events_of<ev::Rejected>(lb.client(b).events);
        CHECK(kicked.size() == 1 && kicked[0].reason == RejectReason::Kicked);
        CHECK(!lb.client(b).session.active());
        CHECK(has_left(lb.client(0).events, b_id));
        CHECK(no_ghost_transforms(lb.client(0).events));
        CHECK_EQ(lb.host().session.remote_count(), std::size_t{1});
    }
}
