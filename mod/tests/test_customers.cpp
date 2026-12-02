#include "Check.h"

#include "core/CustomerRoster.h"
#include "core/Protocol.h"

#include <string>

using namespace gsscoop::core;

namespace
{

const std::string k_customer = "/Game/Blueprints/AICharacters/Customers/Customer_NBM_FE_16.Customer_NBM_FE_16_C";
const std::string k_car = "/Game/Blueprints/Vehicles/NewCar_06_BP.NewCar_06_BP_C";

CustomerSpawnMsg spawn_desc(bool with_car)
{
    CustomerSpawnMsg s;
    s.character_class = k_customer;
    s.pos = {100.f, 200.f, 30.f};
    s.rot = {0.f, 90.f, 0.f};
    if (with_car)
    {
        s.vehicle_class = k_car;
        s.vehicle_pos = {110.f, 220.f, 0.f};
    }
    return s;
}

struct Ids
{
    NetId next{50};
    NetId operator()() { return next++; }
};

} // namespace

TEST(customers_messages_round_trip_and_reject_bad_ones)
{
    CustomerSpawnMsg s = spawn_desc(true);
    s.id = 3;
    s.vehicle = 4;
    const auto back = decode(encode(s));
    CHECK(back.has_value());
    if (back)
    {
        const auto& m = std::get<CustomerSpawnMsg>(*back);
        CHECK(m.id == 3 && m.vehicle == 4 && m.character_class == k_customer && m.vehicle_class == k_car);
        CHECK(m.pos.y == 200.f && m.rot.yaw == 90.f && m.vehicle_pos.x == 110.f);
    }
    CHECK(decode(encode(CustomerGoneMsg{4})).has_value());

    CustomerSpawnMsg bad = s;
    bad.id = k_no_entity;
    CHECK(!decode(encode(bad)).has_value());
    bad = s;
    bad.vehicle = bad.id;
    CHECK(!decode(encode(bad)).has_value());
    bad = s;
    bad.character_class.clear();
    CHECK(!decode(encode(bad)).has_value());
    bad = s;
    bad.vehicle_class.clear();  // a car id without a car class
    CHECK(!decode(encode(bad)).has_value());
    CHECK(!decode(encode(CustomerGoneMsg{k_no_entity})).has_value());
}

TEST(customers_host_announces_each_customer_once)
{
    CustomerRoster roster;
    Ids ids;
    const auto first = roster.add(0x1000, 0x2000, spawn_desc(true), std::ref(ids));
    CHECK(first && first->id == 50 && first->vehicle == 51);
    CHECK(!roster.add(0x1000, 0x2000, spawn_desc(true), std::ref(ids)).has_value());  // StartAI fires twice

    const auto walker = roster.add(0x3000, 0, spawn_desc(true), std::ref(ids));
    CHECK(walker && walker->vehicle == k_no_entity && walker->vehicle_class.empty());

    const auto passenger = roster.add(0x4000, 0x2000, spawn_desc(true), std::ref(ids));
    CHECK(passenger && passenger->vehicle == 51);  // same car, same id
    CHECK_EQ(roster.customers(), std::size_t{3});
    CHECK(!roster.add(0, 0, spawn_desc(false), std::ref(ids)).has_value());
}

TEST(customers_host_reports_gone_actors_and_snapshots_the_rest)
{
    CustomerRoster roster;
    Ids ids;
    roster.add(0x1000, 0x2000, spawn_desc(true), std::ref(ids));  // customer 50, car 51
    roster.add(0x3000, 0, spawn_desc(false), std::ref(ids));       // customer 52

    CHECK_EQ(roster.remove(0x2000), NetId{51});  // car drove off first
    CHECK_EQ(roster.remove(0x2000), k_no_entity);
    CHECK_EQ(roster.remove(0x9999), k_no_entity);
    const auto* driver = roster.find(50);
    CHECK(driver && driver->vehicle == k_no_entity && driver->vehicle_class.empty());

    CHECK_EQ(roster.remove(0x3000), NetId{52});
    const auto snap = roster.snapshot();
    CHECK(snap.size() == 1 && snap[0].id == 50);
    CHECK(decode(encode(snap[0])).has_value());  // a carless snapshot entry is still a valid message
    CHECK_EQ(roster.handles().size(), std::size_t{1});
}

TEST(customers_client_mirrors_spawns_and_gone)
{
    CustomerRoster roster;
    CustomerSpawnMsg s = spawn_desc(true);
    s.id = 7;
    s.vehicle = 8;
    roster.on_spawn(s);
    CHECK_EQ(roster.customers(), std::size_t{1});
    roster.on_gone(8);
    CHECK(roster.find(7) && roster.find(7)->vehicle == k_no_entity);
    roster.on_gone(7);
    CHECK_EQ(roster.customers(), std::size_t{0});
    roster.on_gone(99);  // unknown ids are ignored
}
