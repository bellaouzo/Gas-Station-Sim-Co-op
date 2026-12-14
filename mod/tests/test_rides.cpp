#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/protocol/VehicleMessages.h"
#include "core/sync/RideSeats.h"

#include <optional>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

constexpr NetId k_rudy = 12;
constexpr NetId k_towy = 13;
constexpr PlayerId k_host = 1;

} // namespace

TEST(rides_first_rider_takes_the_left_seat_then_the_right)
{
    RideTable t;
    const RideBoard a = t.board(2, k_rudy, k_host, true);
    CHECK(a.refusal == RideRefusal::None);
    CHECK_EQ(a.seat, 0);
    CHECK(a.changed);
    const RideBoard b = t.board(3, k_rudy, k_host, true);
    CHECK(b.refusal == RideRefusal::None);
    CHECK_EQ(b.seat, 1);
    CHECK_EQ(t.rides().size(), 2u);
}

TEST(rides_a_full_vehicle_refuses)
{
    RideTable t;
    t.board(2, k_rudy, k_host, true);
    t.board(3, k_rudy, k_host, true);
    const RideBoard c = t.board(4, k_rudy, k_host, true);
    CHECK(c.refusal == RideRefusal::Full);
    CHECK(!c.changed);
    CHECK(!t.ride_of(4).has_value());
}

TEST(rides_need_another_driver_and_a_known_vehicle)
{
    RideTable t;
    CHECK(t.board(2, k_rudy, k_no_player, true).refusal == RideRefusal::NoDriver);
    CHECK(t.board(2, k_rudy, 2, true).refusal == RideRefusal::IsDriver);
    CHECK(t.board(2, k_rudy, k_host, false).refusal == RideRefusal::NoVehicle);
    CHECK(t.board(2, k_no_entity, k_host, true).refusal == RideRefusal::NoVehicle);
    CHECK(t.empty());
}

TEST(rides_asking_again_keeps_the_seat)
{
    RideTable t;
    t.board(2, k_rudy, k_host, true);
    t.board(3, k_rudy, k_host, true);
    t.leave(2);
    const RideBoard again = t.board(3, k_rudy, k_host, true);
    CHECK(again.refusal == RideRefusal::None);
    CHECK_EQ(again.seat, 1);
    CHECK(!again.changed);
}

TEST(rides_a_rider_moves_to_another_vehicle)
{
    RideTable t;
    t.board(2, k_rudy, k_host, true);
    const RideBoard moved = t.board(2, k_towy, 3, true);
    CHECK(moved.changed);
    const auto mine = t.ride_of(2);
    CHECK(mine.has_value() && mine->vehicle == k_towy && mine->seat == 0);
    CHECK_EQ(t.rides().size(), 1u);
}

TEST(rides_leave_and_drop)
{
    RideTable t;
    t.board(2, k_rudy, k_host, true);
    t.board(3, k_rudy, k_host, true);
    t.board(4, k_towy, k_host, true);
    CHECK(t.leave(2));
    CHECK(!t.leave(2));
    CHECK(t.drop_vehicle(k_rudy));
    CHECK(!t.drop_vehicle(k_rudy));
    CHECK(t.vehicles() == std::vector<NetId>{k_towy});
    // a rider who took the wheel of the same vehicle
    CHECK(t.settle(k_towy, 4));
    CHECK(t.empty());
    CHECK(!t.settle(k_towy, k_no_player));
}

TEST(rides_a_freed_seat_is_taken_again)
{
    RideTable t;
    t.board(2, k_rudy, k_host, true);
    t.board(3, k_rudy, k_host, true);
    t.leave(2);
    CHECK_EQ(t.board(4, k_rudy, k_host, true).seat, 0);
}

TEST(rides_client_mirrors_the_host_table)
{
    RideTable host;
    host.board(3, k_towy, k_host, true);
    host.board(2, k_rudy, k_host, true);
    RideTable client;
    CHECK(client.assign(host.rides()));
    CHECK(!client.assign(host.rides()));
    // the same rides in another order are no change
    std::vector<RideSeat> reversed(host.rides().rbegin(), host.rides().rend());
    CHECK(!client.assign(reversed));
    CHECK(client.vehicles() == (std::vector<NetId>{k_rudy, k_towy}));
    CHECK(client.assign({}));
    CHECK(client.empty());
}

TEST(rides_spots_are_left_and_right_of_the_cab)
{
    const Vec3 left = ride_spot(0);
    const Vec3 right = ride_spot(1);
    CHECK_NEAR(left.y, -k_ride_side, 0.001);
    CHECK_NEAR(right.y, k_ride_side, 0.001);
    CHECK_NEAR(left.x, right.x, 0.001);
    CHECK_NEAR(right.z, k_ride_height, 0.001);
    // outside the cab, which is about 56 cm to each side
    CHECK(k_ride_side > 56.f);
    const Vec3 out = ride_exit(0);
    CHECK(out.y < left.y);
    CHECK(ride_exit(1).y > right.y);
    CHECK_NEAR(out.x, left.x, 0.001);
}

TEST(rides_ask_round_trip)
{
    CHECK(decode_ride_ask(encode_ride_ask(true)) == std::optional<bool>(true));
    CHECK(decode_ride_ask(encode_ride_ask(false)) == std::optional<bool>(false));
    const Bytes bad{2};
    CHECK(!decode_ride_ask(bad).has_value());
    CHECK(!decode_ride_ask(Bytes{}).has_value());
}

TEST(rides_message_checks)
{
    CHECK((RideSeatsMsg{{RideSeat{k_rudy, 0, 2}}}.valid()));
    CHECK((RideSeatsMsg{}.valid()));
    CHECK(!(RideSeatsMsg{{RideSeat{k_rudy, k_ride_seats, 2}}}.valid()));
    CHECK(!(RideSeatsMsg{{RideSeat{k_no_entity, 0, 2}}}.valid()));
    CHECK(!(RideSeatsMsg{{RideSeat{k_rudy, 0, k_no_player}}}.valid()));
    RideSeatsMsg many;
    many.rides.assign(k_max_rides + 1, RideSeat{k_rudy, 0, 2});
    CHECK(!many.valid());
    const auto back = decode(encode(RideSeatsMsg{{RideSeat{k_rudy, 1, 3}}}));
    CHECK(back.has_value());
    const auto* got = back ? std::get_if<RideSeatsMsg>(&*back) : nullptr;
    CHECK(got && got->rides.size() == 1 && got->rides[0] == (RideSeat{k_rudy, 1, 3}));
}

TEST(rides_wish_sends_each_ask_once)
{
    RideWish w;
    CHECK(!w.take(0.0).has_value());
    w.ask_on(k_rudy);
    CHECK(w.waiting_on());
    const auto ask = w.take(1.0);
    CHECK(ask.has_value() && ask->vehicle == k_rudy && ask->on);
    CHECK(!w.take(1.1).has_value());
    w.answered();
    CHECK(!w.waiting_on());
    CHECK(!w.take(5.0).has_value());
}

TEST(rides_wish_keeps_asking_to_get_off_until_the_table_agrees)
{
    RideWish w;
    w.ask_off(k_rudy);
    CHECK(w.leaving());
    const auto first = w.take(10.0);
    CHECK(first.has_value() && !first->on);
    w.answered();
    // the table still has the rider (a lost answer)
    w.heard(RideSeat{k_rudy, 0, 2});
    CHECK(w.leaving());
    CHECK(!w.take(11.0).has_value());
    const auto again = w.take(10.0 + RideWish::k_retry);
    CHECK(again.has_value() && again->vehicle == k_rudy && !again->on);
    w.answered();
    w.heard(std::nullopt);
    CHECK(!w.leaving());
    CHECK(!w.take(20.0).has_value());
}

TEST(rides_wish_getting_on_again_ends_the_leaving)
{
    RideWish w;
    w.ask_off(k_rudy);
    w.take(1.0);
    w.ask_on(k_rudy);
    CHECK(!w.leaving());
    const auto ask = w.take(1.5);
    CHECK(ask.has_value() && ask->on);
}
