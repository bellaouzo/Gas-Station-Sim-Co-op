#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/DeliverySync.h"
#include "core/sync/StockReplica.h"

#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_soda = "/Game/Items/Soda.Soda_C";
const std::string k_chips = "/Game/Items/Chips.Chips_C";

TruckState loaded(std::uint8_t flags = 0)
{
    return TruckState{flags, {{k_soda, 24}, {k_chips, 12}}};
}

} // namespace

TEST(delivery_host_sends_only_changes)
{
    DeliveryHost h;
    const auto first = h.observe(7, loaded());
    CHECK(first.has_value());
    CHECK_EQ(first->truck, NetId{7});
    CHECK_EQ(first->cargo.size(), std::size_t{2});
    CHECK(!h.observe(7, loaded()).has_value());
    const auto parked = h.observe(7, loaded(k_truck_parked | k_truck_door_left));
    CHECK(parked.has_value());
    CHECK_EQ(parked->flags, std::uint8_t{k_truck_parked | k_truck_door_left});
    CHECK(h.observe(7, TruckState{k_truck_parked, {}}).has_value());
    CHECK(!h.observe(k_no_entity, loaded()).has_value());
}

TEST(delivery_host_reports_gone_trucks_once)
{
    DeliveryHost h;
    h.observe(7, loaded());
    h.observe(8, loaded());
    const auto gone = h.drop_missing({8});
    CHECK_EQ(gone.size(), std::size_t{1});
    CHECK_EQ(gone[0].truck, NetId{7});
    CHECK_EQ(gone[0].flags, k_truck_gone);
    CHECK(h.drop_missing({8}).empty());
    CHECK_EQ(h.snapshot().size(), std::size_t{1});
    CHECK(h.observe(7, loaded()).has_value()); // a new truck with that id is announced again
}

TEST(delivery_first_pallet_request_wins)
{
    DeliveryHost h;
    CHECK(h.grant(7, 2, loaded().cargo));
    CHECK(!h.grant(7, 3, loaded().cargo));
    CHECK(!h.grant(7, 2, loaded().cargo));
    CHECK_EQ(h.carrier(7), PlayerId{2});
    CHECK(!h.grant(8, 3, {}));            // nothing to carry
    CHECK(!h.grant(8, 3, {{k_soda, 0}})); // nothing to carry
    CHECK(!h.grant(k_no_entity, 3, loaded().cargo));
    CHECK_EQ(h.carrier(8), k_no_player);
}

TEST(delivery_session_end_releases_every_pallet_once)
{
    DeliveryHost h;
    h.grant(7, 2, loaded().cargo);
    h.grant(8, 3, {{k_soda, 5}});
    CHECK_EQ(h.carried(), std::size_t{2});
    const auto goods = h.release_everyone();
    CHECK_EQ(goods.size(), std::size_t{2});
    CHECK_EQ(total(goods[0]) + total(goods[1]), 41);
    CHECK_EQ(h.carried(), std::size_t{0});
    CHECK(!h.finish(7, 2).has_value()); // a late PalletDone places nothing twice
    CHECK(h.release_everyone().empty());
}

TEST(delivery_finished_pallet_returns_its_goods_once)
{
    DeliveryHost h;
    h.grant(7, 2, loaded().cargo);
    CHECK(!h.finish(7, 3).has_value()); // not the carrier
    CHECK_EQ(h.carrier(7), PlayerId{2});
    const auto goods = h.finish(7, 2);
    CHECK(goods.has_value());
    CHECK_EQ(total(*goods), 36);
    CHECK_EQ(h.carrier(7), k_no_player);
    CHECK(!h.finish(7, 2).has_value()); // already finished
}

TEST(delivery_failed_pallet_gives_the_goods_back)
{
    DeliveryHost h;
    h.grant(7, 2, loaded().cargo);
    const auto back = h.finish(7, 2);
    CHECK(back.has_value());
    CHECK_EQ(total(*back), 36);
    CHECK(h.grant(7, 3, *back)); // the truck can be unloaded again
}

TEST(delivery_leaving_carrier_releases_its_pallets)
{
    DeliveryHost h;
    h.grant(7, 2, loaded().cargo);
    h.grant(8, 3, {{k_soda, 5}});
    h.grant(9, 2, {{k_chips, 1}});
    const auto released = h.release_all(2);
    CHECK_EQ(released.size(), std::size_t{2});
    CHECK_EQ(total(released[0]) + total(released[1]), 37);
    CHECK_EQ(h.carried(), std::size_t{1});
    CHECK(h.release_all(2).empty());
}

TEST(delivery_client_keeps_host_states)
{
    DeliveryClient c;
    CHECK(!c.truck_on_road());
    c.on_state(truck_msg(7, loaded(k_truck_parked)));
    CHECK(c.truck_on_road());
    CHECK(c.find(7) != nullptr);
    CHECK(*c.find(7) == loaded(k_truck_parked));
    c.on_state(DeliveryTruckMsg{7, k_truck_gone, {}});
    CHECK(c.find(7) == nullptr);
    CHECK(!c.truck_on_road());
}

TEST(delivery_count_helpers)
{
    const StockCounts before{{k_soda, 5}, {k_chips, 3}};
    const StockCounts after{{k_soda, 9}, {k_chips, 1}, {"/Game/Items/Oil.Oil_C", 2}};
    const StockCounts g = gained(before, after);
    CHECK_EQ(g.size(), std::size_t{2});
    CHECK_EQ(g.at(k_soda), 4);
    CHECK_EQ(g.at("/Game/Items/Oil.Oil_C"), 2);
    CHECK(gained(after, after).empty());

    const StockCounts o = overlap({{k_soda, 10}, {k_chips, 2}}, {{k_soda, 4}});
    CHECK_EQ(o.size(), std::size_t{1});
    CHECK_EQ(o.at(k_soda), 4);

    const auto items = items_of({{k_soda, 3}, {k_chips, 0}});
    CHECK_EQ(items.size(), std::size_t{1});
    CHECK((counts_of(items) == StockCounts{{k_soda, 3}}));
    CHECK_EQ(total({{k_soda, 3}, {k_chips, -2}}), 3);
}

TEST(delivery_held_orders_come_due_in_order)
{
    HeldOrders held;
    held.add(2, {{k_soda, 6}}, 100.0);
    held.add(3, {{k_chips, 2}}, 50.0);
    held.add(3, {}, 10.0); // nothing to hold
    CHECK_EQ(held.size(), std::size_t{2});
    CHECK(held.take_due(40.0).empty());
    const auto due = held.take_due(60.0);
    CHECK_EQ(due.size(), std::size_t{1});
    CHECK_EQ(due[0].player, PlayerId{3});
    CHECK_EQ(held.size(), std::size_t{1});
    CHECK_EQ(held.take_due(100.0).size(), std::size_t{1});
    CHECK_EQ(held.size(), std::size_t{0});
}

TEST(delivery_messages_reject_bad_values)
{
    CHECK(!(DeliveryTruckMsg{k_no_entity, 0, {}}.valid()));
    CHECK(!(DeliveryTruckMsg{7, 16, {}}.valid()));
    CHECK((DeliveryTruckMsg{7, k_truck_flags, {}}.valid()));
    CHECK(!(TruckDoorMsg{7, 2, true}.valid()));
    CHECK(!(TruckDoorMsg{k_no_entity, 0, true}.valid()));
    CHECK(!(PalletDoneMsg{k_no_entity, true}.valid()));
    CHECK(!(DeliveryOrderMsg{{}}.valid()));
    CHECK(!decode(encode(Message{DeliveryTruckMsg{7, 16, {}}})).has_value());
    CHECK(!decode(encode(Message{TruckDoorMsg{7, 3, false}})).has_value());
}

namespace
{

// What the host's warehouse gains from one pallet, for each order its done message, the carrier leaving
// and the carrier's warehouse delta can come in. The carrier's game drops the goods, and its warehouse
// poll keeps them out of the deltas.
std::int32_t credited(bool done_first, bool done_arrives, bool dropped)
{
    DeliveryHost host;
    ExpectedGains carrier;
    std::int32_t warehouse = 0;
    host.grant(7, 2, loaded().cargo);
    carrier.expect(loaded().cargo);
    if (dropped)
    {
        std::vector<StockChange> polled{{k_soda, 24, 30}, {k_chips, 12, 12}};
        carrier.absorb(polled);
        for (const auto& change : polled)
        {
            warehouse += change.delta; // the WarehouseDelta sent
        }
    }
    const auto done = [&] {
        if (done_arrives)
        {
            if (const auto goods = host.finish(7, 2))
            {
                warehouse += total(*goods);
            }
        }
    };
    const auto left = [&] {
        for (const auto& goods : host.release_all(2))
        {
            warehouse += total(goods);
        }
    };
    if (done_first)
    {
        done();
        left();
    }
    else
    {
        left();
        done();
    }
    return warehouse;
}

} // namespace

TEST(delivery_pallet_goods_count_once_in_every_order)
{
    for (const bool dropped : {false, true})
    {
        CHECK_EQ(credited(true, true, dropped), 36);   // normal play, then the carrier leaves
        CHECK_EQ(credited(false, true, dropped), 36);  // leaves before its done message is handled
        CHECK_EQ(credited(true, false, dropped), 36);  // leaves before sending it
        CHECK_EQ(credited(false, false, dropped), 36); // leaves while carrying
    }
}

TEST(delivery_expected_gains_are_not_reported)
{
    ExpectedGains e;
    e.expect({{k_soda, 24}, {k_chips, 0}});
    CHECK(!e.empty());
    std::vector<StockChange> changes{{k_soda, 10, 10}, {k_chips, 3, 3}, {k_soda, -2, 8}};
    const StockCounts taken = e.absorb(changes);
    CHECK((taken == StockCounts{{k_soda, 10}}));
    CHECK_EQ(changes.size(), std::size_t{2}); // chips and the loss stay
    std::vector<StockChange> more{{k_soda, 20, 28}};
    e.absorb(more);
    CHECK_EQ(more.size(), std::size_t{1});
    CHECK_EQ(more[0].delta, 6); // only 14 were still expected
    CHECK(e.empty());
    e.expect({{k_soda, 5}});
    CHECK((e.take_left() == StockCounts{{k_soda, 5}}));
    CHECK(e.empty());
}

TEST(delivery_carry_reporter_sends_changes_only)
{
    CarryReporter r;
    CHECK(!r.next(PalletCarryMsg{}, 0.0).has_value()); // nothing carried yet
    PalletCarryMsg carry{9, true, "/Game/Pallet.Pallet", {100.f, 0.f, -20.f}, 0.f};
    const auto first = r.next(carry, 1.0);
    CHECK(first.has_value());
    CHECK_EQ(first->sender, k_no_player);
    CHECK(!r.next(carry, 2.0).has_value());
    carry.offset.z = -25.f; // under the threshold
    CHECK(!r.next(carry, 3.0).has_value());
    carry.offset.z = -40.f;
    CHECK(!r.next(carry, 1.1).has_value()); // too soon
    CHECK(r.next(carry, 3.0).has_value());
    carry.yaw = 15.f;
    CHECK(r.next(carry, 4.0).has_value());
    const auto stopped = r.next(PalletCarryMsg{0, false, "/Game/Pallet.Pallet", {1.f, 2.f, 3.f}, 4.f}, 4.01);
    CHECK(stopped.has_value());
    CHECK(!stopped->carrying);
    CHECK(stopped->mesh.empty());
    CHECK(!r.next(PalletCarryMsg{}, 5.0).has_value());
}

TEST(delivery_carry_reporter_sends_moves_unreliable_and_the_last_one_again)
{
    CarryReporter r;
    PalletCarryMsg carry{9, true, "/Game/Pallet.Pallet", {100.f, 0.f, -20.f}, 0.f};
    const auto first = r.next(carry, 1.0);
    CHECK(first.has_value());
    CHECK(r.channel() == Channel::Reliable); // picking it up has to arrive
    CHECK_EQ(first->seq, std::uint32_t{1});
    CHECK(!r.next(carry, 3.0).has_value());
    carry.yaw = 15.f;
    CHECK(r.next(carry, 4.0).has_value());
    CHECK(r.channel() == Channel::Unreliable);
    carry.yaw = 18.f; // under the threshold, but it is where the pallet rests
    CHECK(!r.next(carry, 4.25).has_value());
    const auto rest = r.next(carry, 4.5);
    CHECK(rest.has_value());
    CHECK(r.channel() == Channel::Reliable);
    CHECK_EQ(rest->yaw, 18.f);
    CHECK_EQ(rest->seq, std::uint32_t{3});
    CHECK(!r.next(carry, 9.0).has_value()); // once
    carry.yaw = 40.f;
    CHECK(r.next(carry, 10.0).has_value());
    const auto down = r.next(PalletCarryMsg{}, 10.1);
    CHECK(down.has_value());
    CHECK(r.channel() == Channel::Reliable);
    CHECK(!r.next(PalletCarryMsg{}, 12.0).has_value()); // putting it down was the last word
}

TEST(delivery_carry_event_tells_a_move_from_a_change)
{
    const PalletCarryMsg a{2, true, "/Game/Pallet.Pallet", {100.f, 0.f, -20.f}, 0.f};
    PalletCarryMsg b = a;
    b.offset.x = 50.f;
    b.yaw = 30.f;
    b.seq = 4;
    CHECK(!carry_event(a, b));
    b.mesh = "/Game/Other.Other";
    CHECK(carry_event(a, b));
    CHECK(carry_event(a, PalletCarryMsg{}));
}

TEST(delivery_carry_board_keeps_current_carriers)
{
    CarryBoard b;
    b.set(2, PalletCarryMsg{0, true, "/Game/Pallet.Pallet", {}, 0.f});
    b.set(3, PalletCarryMsg{0, true, "/Game/Pallet.Pallet", {}, 0.f});
    b.set(k_no_player, PalletCarryMsg{0, true, "", {}, 0.f});
    b.set(3, PalletCarryMsg{});
    CHECK(b.find(2) != nullptr);
    CHECK(b.find(3) == nullptr);
    const auto now = b.snapshot();
    CHECK_EQ(now.size(), std::size_t{1});
    CHECK_EQ(now[0].sender, PlayerId{2});
    b.remove(2);
    CHECK(b.snapshot().empty());
}

TEST(delivery_pallet_carry_rejects_bad_values)
{
    CHECK((PalletCarryMsg{2, true, "/Game/Pallet.Pallet", {90.f, 0.f, -20.f}, 5.f}.valid()));
    CHECK(!(PalletCarryMsg{2, true, "", {5000.f, 0.f, 0.f}, 0.f}.valid()));
    CHECK(!(PalletCarryMsg{2, true, "", {0.f, 0.f, 0.f}, std::nanf("")}.valid()));
    CHECK(!(PalletCarryMsg{2, true, std::string(600, 'a'), {}, 0.f}.valid()));
}
