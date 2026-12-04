#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/DeliverySync.h"

#include <set>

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

TEST(delivery_dropped_pallet_returns_nothing)
{
    DeliveryHost h;
    h.grant(7, 2, loaded().cargo);
    CHECK(!h.finish(7, 3, true).has_value()); // not the carrier
    CHECK_EQ(h.carrier(7), PlayerId{2});
    CHECK(!h.finish(7, 2, true).has_value());
    CHECK_EQ(h.carrier(7), k_no_player);
    CHECK(!h.finish(7, 2, false).has_value()); // already finished
}

TEST(delivery_failed_pallet_gives_the_goods_back)
{
    DeliveryHost h;
    h.grant(7, 2, loaded().cargo);
    const auto back = h.finish(7, 2, false);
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
