#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/SeatedPoses.h"

#include <cmath>
#include <cstdint>
#include <map>
#include <set>

using namespace gsscoop::core;

namespace
{

constexpr NetId k_car = 10;
constexpr NetId k_driver = 11;
constexpr std::uint8_t k_seated = k_pose_in_vehicle | k_pose_anim_vehicle;

NetId car_of(NetId id)
{
    return id == k_driver ? k_car : k_no_entity;
}

AiPose car_at(float x, float yaw)
{
    return AiPose{k_car, {x, 200.f, 30.f}, {0.f, yaw, 0.f}, 0};
}

// The driver sits 50 cm to the car's left and 40 up, turned as the car is.
AiPose driver_in(const AiPose& car)
{
    const float rad = car.rot.yaw * 3.14159265f / 180.f;
    const float c = std::cos(rad), s = std::sin(rad);
    return AiPose{k_driver,
                  {car.pos.x + 0.f * c - (-50.f) * s, car.pos.y + 0.f * s + (-50.f) * c, car.pos.z + 40.f},
                  car.rot,
                  k_seated};
}

AiTransformsMsg tick(std::uint32_t seq, std::vector<AiPose> poses)
{
    return AiTransformsMsg{seq, seq * 0.05, std::move(poses)};
}

std::set<NetId> ids(const std::vector<AiTransformsMsg>& parts)
{
    std::set<NetId> out;
    for (const auto& part : parts)
    {
        for (const auto& p : part.poses)
        {
            out.insert(p.id);
        }
    }
    return out;
}

} // namespace

TEST(seated_poses_skip_a_driver_who_sits_still_in_a_moving_car)
{
    SeatSkip skip;
    std::uint32_t seq = 0;
    // a new seat goes out, and again on the next sends in case that packet is lost
    for (int i = 0; i <= SeatSkip::k_flag_repeats; ++i)
    {
        ++seq;
        const AiPose car = car_at(seq * 80.f, seq * 15.f);
        CHECK_EQ(ids(skip.pack(tick(seq, {car, driver_in(car)}), car_of, seq * 0.05)),
                 (std::set<NetId>{k_car, k_driver}));
    }
    CHECK_EQ(skip.take_skipped(), std::size_t{0});
    ++seq;
    const AiPose car2 = car_at(seq * 80.f, seq * 15.f);
    CHECK_EQ(ids(skip.pack(tick(seq, {car2, driver_in(car2)}), car_of, seq * 0.05)), std::set<NetId>{k_car});
    CHECK_EQ(skip.take_skipped(), std::size_t{1});
    // without its car in the tick the driver goes out as before
    ++seq;
    CHECK_EQ(ids(skip.pack(tick(seq, {driver_in(car2)}), car_of, seq * 0.05)), std::set<NetId>{k_driver});
}

TEST(seated_poses_send_a_new_seat_new_flags_and_now_and_then)
{
    SeatSkip skip;
    const AiPose car = car_at(0.f, 0.f);
    skip.pack(tick(1, {car, driver_in(car)}), car_of, 0.0);
    AiPose moved = driver_in(car);
    moved.pos.z += 5.f;
    CHECK(ids(skip.pack(tick(2, {car, moved}), car_of, 0.05)).contains(k_driver));
    AiPose flagged = moved;
    flagged.flags |= k_pose_anim_entered;
    CHECK(ids(skip.pack(tick(3, {car, flagged}), car_of, 0.10)).contains(k_driver));
    // the new flags are repeated, then the seat is left out until the keepalive
    CHECK(ids(skip.pack(tick(4, {car, flagged}), car_of, 0.15)).contains(k_driver));
    CHECK(ids(skip.pack(tick(5, {car, flagged}), car_of, 0.20)).contains(k_driver));
    CHECK(!ids(skip.pack(tick(6, {car, flagged}), car_of, 0.25)).contains(k_driver));
    CHECK(!ids(skip.pack(tick(7, {car, flagged}), car_of, 0.30)).contains(k_driver));
    CHECK(ids(skip.pack(tick(8, {car, flagged}), car_of, 0.21 + SeatSkip::k_keepalive)).contains(k_driver));
    AiPose out = flagged;
    out.flags = 0;
    CHECK(ids(skip.pack(tick(9, {car, out}), car_of, 1.3)).contains(k_driver));
}

TEST(seated_poses_pack_starts_over_on_every_call)
{
    SeatSkip skip;
    AiTransformsMsg big = tick(1, {});
    for (NetId id = 100; id < 100 + 2 * k_max_poses_per_packet; ++id)
    {
        big.poses.push_back(AiPose{id, {1.f, 2.f, 3.f}, {}, 0});
    }
    CHECK_EQ(skip.pack(big, car_of, 0.0).size(), std::size_t{2});
    const auto& small = skip.pack(tick(2, {car_at(0.f, 0.f)}), car_of, 0.05);
    CHECK_EQ(small.size(), std::size_t{1});
    CHECK_EQ(small[0].seq, std::uint32_t{2});
    CHECK_EQ(small[0].poses.size(), std::size_t{1});
    CHECK(skip.pack(tick(3, {}), car_of, 0.10).empty());
}

TEST(seated_poses_index_finds_the_first_pose_of_an_id)
{
    PoseIndex index;
    index.build({AiPose{7, {}, {}, 0}, AiPose{3, {}, {}, 0}, AiPose{7, {}, {}, 0}});
    CHECK_EQ(index.find(7), std::size_t{0});
    CHECK_EQ(index.find(3), std::size_t{1});
    CHECK_EQ(index.find(4), PoseIndex::k_none);
    index.build({AiPose{4, {}, {}, 0}});
    CHECK_EQ(index.find(4), std::size_t{0});
    CHECK_EQ(index.find(7), PoseIndex::k_none);
}

TEST(seated_poses_seat_of_a_pose_puts_the_rider_back)
{
    const Pose car{{500.f, -200.f, 30.f}, {2.f, 135.f, -1.f}, {}};
    const Pose rider{{460.f, -170.f, 75.f}, {0.f, 140.f, 0.f}, {}};
    const Pose seat = seat_in(car, rider);
    const Pose back = rider_at(car, seat);
    CHECK_NEAR(back.pos.x, rider.pos.x, 0.01f);
    CHECK_NEAR(back.pos.y, rider.pos.y, 0.01f);
    CHECK_NEAR(back.pos.z, rider.pos.z, 0.01f);
    CHECK_NEAR(std::remainder(back.rot.yaw - rider.rot.yaw, 360.f), 0.f, 0.05f);
    // the same seat in a car that moved on
    const Pose later{{900.f, 100.f, 30.f}, {2.f, 135.f, -1.f}, {}};
    const Pose moved = rider_at(later, seat);
    CHECK_NEAR(moved.pos.x - rider.pos.x, 400.f, 0.01f);
    CHECK_NEAR(moved.pos.y - rider.pos.y, 300.f, 0.01f);
}

TEST(seated_poses_keep_a_driver_in_the_packet_of_its_car)
{
    SeatSkip skip;
    AiTransformsMsg msg = tick(1, {});
    for (NetId id = 100; id < 100 + k_max_poses_per_packet - 1; ++id)
    {
        msg.poses.push_back(AiPose{id, {1.f, 2.f, 3.f}, {}, 0});
    }
    const AiPose car = car_at(0.f, 0.f);
    msg.poses.insert(msg.poses.begin(), driver_in(car));
    msg.poses.push_back(car);
    const auto parts = skip.pack(msg, car_of, 0.0);
    CHECK_EQ(parts.size(), std::size_t{2});
    for (const auto& part : parts)
    {
        CHECK(part.poses.size() <= k_max_poses_per_packet);
        CHECK_EQ(part.seq, std::uint32_t{1});
    }
    CHECK_EQ(parts[1].poses.size(), std::size_t{2});
    CHECK_EQ(parts[1].poses[0].id, k_car);
    CHECK_EQ(parts[1].poses[1].id, k_driver);
}

TEST(seated_poses_client_puts_the_driver_back_where_the_host_has_it)
{
    SeatSkip host;
    SeatFollow client;
    for (std::uint32_t seq = 1; seq <= 20; ++seq)
    {
        const AiPose car = car_at(seq * 60.f, seq * 7.f);
        const AiPose driver = driver_in(car);
        for (const auto& part : host.pack(tick(seq, {car, driver}), car_of, seq * 0.05))
        {
            // through the wire, packed
            auto back = std::get<AiTransformsMsg>(*decode(encode(part)));
            client.fill(back, car_of);
            const AiPose* got = nullptr;
            for (const auto& p : back.poses)
            {
                got = p.id == k_driver ? &p : got;
            }
            CHECK(got != nullptr);
            if (got)
            {
                CHECK_NEAR(got->pos.x, driver.pos.x, 0.5f);
                CHECK_NEAR(got->pos.y, driver.pos.y, 0.5f);
                CHECK_NEAR(got->pos.z, driver.pos.z, 0.5f);
                CHECK_NEAR(std::remainder(got->rot.yaw - driver.rot.yaw, 360.f), 0.f, 0.1f);
                CHECK_EQ(got->flags, k_seated);
            }
        }
    }
}

TEST(seated_poses_client_lets_go_once_the_driver_gets_out)
{
    SeatFollow client;
    const AiPose car = car_at(0.f, 0.f);
    AiTransformsMsg first = tick(1, {car, driver_in(car)});
    client.fill(first, car_of);
    AiTransformsMsg moving = tick(2, {car_at(50.f, 0.f)});
    client.fill(moving, car_of);
    CHECK_EQ(moving.poses.size(), std::size_t{2});
    AiPose out = driver_in(car);
    out.flags = 0;
    AiTransformsMsg left = tick(3, {car, out});
    client.fill(left, car_of);
    AiTransformsMsg away = tick(4, {car_at(90.f, 0.f)});
    client.fill(away, car_of);
    CHECK_EQ(away.poses.size(), std::size_t{1});
    // a driver forgotten (CustomerGone) is never filled in again
    AiTransformsMsg again = tick(5, {car, driver_in(car)});
    client.fill(again, car_of);
    client.forget(k_driver);
    AiTransformsMsg later = tick(6, {car_at(120.f, 0.f)});
    client.fill(later, car_of);
    CHECK_EQ(later.poses.size(), std::size_t{1});
}
