#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/VehicleStates.h"

#include <optional>
#include <set>
#include <string>
#include <utility>

using namespace gsscoop::core;

TEST(vehicle_flags_map_the_hood_states)
{
    CHECK(!hood_is_open(k_hood_closed));
    CHECK(!hood_is_open(k_hood_closing));
    CHECK(hood_is_open(k_hood_open));
    CHECK(hood_is_open(k_hood_opening));
    CHECK(!hood_is_open(4));
    CHECK_EQ(vehicle_flags(false, false, false, k_hood_closed), std::uint8_t{0});
    CHECK_EQ(vehicle_flags(true, false, false, k_hood_closing), std::uint8_t{k_vehicle_parked});
    CHECK_EQ(vehicle_flags(false, true, true, k_hood_opening),
             std::uint8_t{k_vehicle_lamps | k_vehicle_alarm | k_vehicle_hood_open});
    CHECK_EQ(vehicle_flags(true, true, true, k_hood_open), std::uint8_t{k_vehicle_flags});
}

TEST(vehicle_host_sends_only_changes)
{
    VehicleStateHost h;
    const auto first = h.observe(5, 0);
    CHECK(first.has_value());
    CHECK(first && first->vehicle == 5 && first->flags == 0);
    CHECK(!h.observe(5, 0).has_value());
    const auto parked = h.observe(5, k_vehicle_parked);
    CHECK(parked && parked->flags == k_vehicle_parked);
    CHECK(!h.observe(5, k_vehicle_parked).has_value());
    CHECK(!h.observe(5, k_vehicle_parked | 0x80).has_value()); // unknown bits are dropped
    CHECK(h.observe(5, k_vehicle_parked | k_vehicle_hood_open).has_value());
    CHECK(!h.observe(k_no_entity, k_vehicle_lamps).has_value());
}

TEST(vehicle_host_forgets_gone_cars_and_snapshots_the_rest)
{
    VehicleStateHost h;
    h.observe(5, k_vehicle_lamps);
    h.observe(6, k_vehicle_parked);
    h.observe(7, 0);
    CHECK_EQ(h.snapshot().size(), std::size_t{3});
    h.keep_only(std::set<NetId>{6, 7});
    CHECK_EQ(h.size(), std::size_t{2});
    h.forget(7);
    const auto snap = h.snapshot();
    CHECK_EQ(snap.size(), std::size_t{1});
    CHECK(snap.size() == 1 && snap[0].vehicle == 6 && snap[0].flags == k_vehicle_parked);
    CHECK(h.observe(5, k_vehicle_lamps).has_value()); // a forgotten car is new again
}

TEST(vehicle_client_holds_flags_until_the_replica_exists)
{
    VehicleStateClient c;
    c.on_msg(VehicleStateMsg{5, k_vehicle_parked | k_vehicle_lamps});
    CHECK(!c.take(5, 0).has_value()); // no replica yet
    CHECK(!c.take(6, 100).has_value());
    const auto first = c.take(5, 100);
    CHECK(first.has_value());
    CHECK(first && first->fresh && first->changed == k_vehicle_flags &&
          first->flags == (k_vehicle_parked | k_vehicle_lamps));
    CHECK(!c.take(5, 100).has_value());
}

TEST(vehicle_client_applies_only_what_changed)
{
    VehicleStateClient c;
    c.on_msg(VehicleStateMsg{5, k_vehicle_parked});
    c.take(5, 100);
    c.on_msg(VehicleStateMsg{5, k_vehicle_parked | k_vehicle_hood_open});
    const auto hood = c.take(5, 100);
    CHECK(hood && !hood->fresh && hood->changed == k_vehicle_hood_open);
    c.on_msg(VehicleStateMsg{5, k_vehicle_hood_open});
    const auto left = c.take(5, 100);
    CHECK(left && left->changed == k_vehicle_parked && left->flags == k_vehicle_hood_open);
    c.on_msg(VehicleStateMsg{5, k_vehicle_lamps});
    c.on_msg(VehicleStateMsg{5, k_vehicle_hood_open}); // back before it was shown
    CHECK(!c.take(5, 100).has_value());
}

TEST(vehicle_client_reapplies_after_a_respawn_and_forgets)
{
    VehicleStateClient c;
    c.on_msg(VehicleStateMsg{5, k_vehicle_alarm});
    c.take(5, 100);
    const auto again = c.take(5, 200);
    CHECK(again && again->fresh && again->flags == k_vehicle_alarm);
    CHECK_EQ(c.vehicles().size(), std::size_t{1});
    CHECK(c.wanted(5) == std::optional<std::uint8_t>(k_vehicle_alarm));
    c.forget(5);
    CHECK(!c.wanted(5).has_value());
    CHECK(!c.take(5, 200).has_value());
    CHECK_EQ(c.size(), std::size_t{0});
}

TEST(vehicle_state_msg_checks)
{
    CHECK((VehicleStateMsg{5, k_vehicle_flags}.valid()));
    CHECK(!(VehicleStateMsg{k_no_entity, 0}.valid()));
    CHECK(!(VehicleStateMsg{5, 16}.valid()));
    const auto r = decode(encode(Message{VehicleStateMsg{77, k_vehicle_parked | k_vehicle_alarm}}));
    const auto* m = r ? std::get_if<VehicleStateMsg>(&*r) : nullptr;
    CHECK(m != nullptr);
    CHECK(m && m->vehicle == 77 && m->flags == (k_vehicle_parked | k_vehicle_alarm));
    CHECK(direction_of<VehicleStateMsg>() == Direction::ToClient);
    CHECK(type_of(Message{VehicleStateMsg{1, 0}}) == MsgType::VehicleState);
}

TEST(hood_click_args_round_trip)
{
    CHECK(decode_hood_click(encode_hood_click(true)) == std::optional<bool>(true));
    CHECK(decode_hood_click(encode_hood_click(false)) == std::optional<bool>(false));
    const Bytes two{1, 0};
    const Bytes bad{2};
    CHECK(!decode_hood_click(Bytes{}).has_value());
    CHECK(!decode_hood_click(two).has_value());
    CHECK(!decode_hood_click(bad).has_value());
}

TEST(hood_click_check_toggles_only_a_parked_car_the_other_way)
{
    CHECK(check_hood_click(true, true, k_hood_closed, true) == HoodCheck::Toggle);
    CHECK(check_hood_click(true, true, k_hood_closing, true) == HoodCheck::Toggle);
    CHECK(check_hood_click(true, true, k_hood_open, false) == HoodCheck::Toggle);
    CHECK(check_hood_click(true, true, k_hood_opening, false) == HoodCheck::Toggle);
    CHECK(check_hood_click(true, true, k_hood_open, true) == HoodCheck::Already);
    CHECK(check_hood_click(true, true, k_hood_opening, true) == HoodCheck::Already);
    CHECK(check_hood_click(true, true, k_hood_closed, false) == HoodCheck::Already);
    CHECK(check_hood_click(false, true, k_hood_closed, true) == HoodCheck::NoCar);
    CHECK(check_hood_click(true, false, k_hood_closed, true) == HoodCheck::NotParked);
    CHECK(check_hood_click(true, true, std::nullopt, true) == HoodCheck::Unknown);
    CHECK(check_hood_click(true, true, std::uint8_t{4}, true) == HoodCheck::Unknown);
    CHECK(std::string(hood_check_text(HoodCheck::NotParked)) == "the car isn't parked");
}

TEST(hood_asks_one_per_car_until_answered)
{
    HoodAsks asks;
    CHECK(asks.add(5, true));
    CHECK(!asks.add(5, false)); // still waiting
    CHECK(asks.add(6, false));
    CHECK(!asks.add(k_no_entity, true));
    using Ask = std::pair<NetId, bool>;
    const auto sent = asks.take_new();
    CHECK_EQ(sent.size(), std::size_t{2});
    CHECK(sent.size() == 2 && sent[0] == Ask(5, true) && sent[1] == Ask(6, false));
    CHECK(asks.take_new().empty());
    CHECK(asks.waiting(5));
    CHECK(!asks.add(5, false));
    asks.answered(5);
    CHECK(!asks.waiting(5));
    CHECK(asks.add(5, false));
    asks.clear();
    CHECK(asks.take_new().empty());
    CHECK(!asks.waiting(6));
}
