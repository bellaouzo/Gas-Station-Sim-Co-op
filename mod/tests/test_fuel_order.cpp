#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/FuelOrderSync.h"

#include <limits>
#include <variant>

using namespace gsscoop::core;

TEST(fuel_order_gain_ignores_noise_and_drops)
{
    CHECK_NEAR(fuel_gained(20.f, 120.f), 100.f, 0.001);
    CHECK_NEAR(fuel_gained(20.f, 20.005f), 0.f, 0.001);
    CHECK_NEAR(fuel_gained(120.f, 20.f), 0.f, 0.001);
    CHECK_NEAR(fuel_gained(0.f, std::numeric_limits<float>::quiet_NaN()), 0.f, 0.001);
}

TEST(fuel_order_tanker_takes_the_oldest_order_first)
{
    HeldFuel h;
    CHECK(h.observe(50.f).empty()); // the host's own pending fuel
    h.add(2, 100.f, 90.0);
    h.add(3, 200.f, 95.0);
    h.set_known(350.f);
    CHECK(h.observe(350.f).empty());
    const auto taken = h.observe(0.f); // a tanker took everything
    CHECK(taken.size() == 2);
    CHECK(taken[0].player == 2 && taken[0].litres == 100.f);
    CHECK(taken[1].player == 3 && taken[1].litres == 200.f);
    CHECK(h.size() == 0);
    CHECK(h.take_due(1000.0, 0.f).empty());
}

TEST(fuel_order_partial_take_leaves_the_rest_held)
{
    HeldFuel h;
    h.observe(0.f);
    h.add(2, 100.f, 90.0);
    h.add(3, 50.f, 95.0);
    h.set_known(150.f);
    const auto taken = h.observe(120.f);
    CHECK(taken.size() == 1 && taken[0].player == 2);
    CHECK_NEAR(taken[0].litres, 30.f, 0.001);
    CHECK_NEAR(h.total(), 120.f, 0.001);
}

TEST(fuel_order_host_orders_do_not_count_as_taken)
{
    HeldFuel h;
    h.observe(0.f);
    h.add(2, 100.f, 90.0);
    h.set_known(100.f);
    CHECK(h.observe(300.f).empty()); // the host ordered 200 L itself
    CHECK_NEAR(h.total(), 100.f, 0.001);
}

TEST(fuel_order_due_orders_are_capped_by_pending)
{
    HeldFuel h;
    h.add(2, 100.f, 90.0);
    h.add(3, 100.f, 91.0);
    h.add(4, 100.f, 500.0);
    CHECK(h.take_due(50.0, 300.f).empty());
    const auto due = h.take_due(95.0, 150.f);
    CHECK(due.size() == 2);
    CHECK_NEAR(due[0].litres, 100.f, 0.001);
    CHECK_NEAR(due[1].litres, 50.f, 0.001);
    CHECK(h.size() == 1);
    CHECK(h.take_due(95.0, 0.f).empty());
    CHECK(h.size() == 1);
}

TEST(fuel_order_bad_values_are_ignored)
{
    HeldFuel h;
    h.add(2, 0.f, 1.0);
    h.add(2, -5.f, 1.0);
    h.add(2, std::numeric_limits<float>::quiet_NaN(), 1.0);
    CHECK(h.size() == 0);
    h.observe(10.f);
    CHECK(h.observe(std::numeric_limits<float>::quiet_NaN()).empty());
}

TEST(fuel_order_message_rejects_bad_values_and_goes_to_the_host)
{
    auto rejected = [](const Message& m) { return !decode(encode(m)).has_value(); };
    CHECK(!rejected(FuelOrderMsg{0, 100.f}));
    CHECK(rejected(FuelOrderMsg{0, 0.f}));
    CHECK(rejected(FuelOrderMsg{0, -100.f}));
    CHECK(rejected(FuelOrderMsg{0, std::numeric_limits<float>::infinity()}));
    CHECK(rejected(FuelOrderMsg{2, 100.f}));
    const auto r = decode(encode(FuelOrderMsg{0, 250.5f}));
    const auto* m = r ? std::get_if<FuelOrderMsg>(&*r) : nullptr;
    CHECK(m != nullptr && m->litres == 250.5f);
    CHECK(direction_of<FuelOrderMsg>() == Direction::ToHost);
}

TEST(fuel_order_any_due_leaves_the_orders_held)
{
    HeldFuel h;
    CHECK(!h.any_due(100.0));
    h.add(2, 100.f, 90.0);
    CHECK(!h.any_due(89.0));
    CHECK(h.any_due(90.0));
    CHECK(h.size() == 1);
}

TEST(fuel_order_poured_fuel_is_not_charged_to_a_late_tanker)
{
    HeldFuel h;
    h.observe(0.f);
    h.add(2, 100.f, 90.0);
    h.set_known(100.f);
    const auto due = h.take_due(90.0, 100.f);
    CHECK(due.size() == 1 && due[0].litres == 100.f);
    h.set_known(0.f); // the pour took it out of the pending fuel
    CHECK(h.observe(0.f).empty());
    CHECK(h.size() == 0);
}
