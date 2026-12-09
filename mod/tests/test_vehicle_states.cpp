#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/VehicleStates.h"

#include <set>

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
