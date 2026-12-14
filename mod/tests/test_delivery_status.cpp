#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/DeliveryStatus.h"

#include <string>
#include <variant>

using namespace gsscoop::core;

namespace
{

const std::string k_tanker = "/Game/Blueprints/Vehicles/OilTruck_BP.OilTruck_BP_C";
const std::string k_painters = "/Game/DLC001_Customization/Blueprints/RepaintService/RepaintTruck_BP.RepaintTruck_BP_C";
const std::string k_garbage = "/Game/Blueprints/Vehicles/TrashTruck_BP.TrashTruck_BP_C";

CustomerSpawnMsg driver(NetId id, NetId car, const std::string& vehicle_class)
{
    CustomerSpawnMsg s;
    s.id = id;
    s.vehicle = car;
    s.character_class = "/Game/Blueprints/AI/Delivery_NBM_Gasoline.Delivery_NBM_Gasoline_C";
    s.vehicle_class = vehicle_class;
    return s;
}

CustomerTaskMsg task(NetId id, const std::string& name)
{
    CustomerTaskMsg t;
    t.id = id;
    t.task = name;
    return t;
}

} // namespace

TEST(delivery_vehicle_by_short_name_or_path)
{
    CHECK(delivery_vehicle("ProductsTruck_BP_C")->bit == k_coming_products);
    CHECK(delivery_vehicle(k_tanker)->bit == k_coming_fuel);
    CHECK(delivery_vehicle(k_painters)->bit == k_coming_painting);
    CHECK(delivery_vehicle(k_garbage)->bit == k_coming_garbage);
    CHECK(delivery_vehicle("TrashTruck_BP_C")->task == "GoToGarbage_C");
    CHECK(delivery_vehicle("/Game/Blueprints/Vehicles/00_Vehicle.00_Vehicle_C") == nullptr);
    CHECK(delivery_vehicle("") == nullptr);
}

TEST(coming_kinds_takes_the_host_queue)
{
    DeliveryClient trucks;
    CustomerRoster roster;
    CustomerTasks tasks;
    CHECK(coming_kinds(0, trucks, roster, tasks) == 0);
    CHECK(coming_kinds(k_coming_products, trucks, roster, tasks) == k_coming_products);
    CHECK(coming_kinds(k_coming_kinds, trucks, roster, tasks) == k_coming_kinds);
    CHECK(coming_kinds(0xFF, trucks, roster, tasks) == k_coming_kinds);
}

TEST(coming_kinds_shows_a_products_truck_until_unloaded)
{
    DeliveryClient trucks;
    CustomerRoster roster;
    CustomerTasks tasks;
    trucks.on_state(truck_msg(7, TruckState{0, {{"/Game/Items/Soda.Soda_C", 24}}}));
    CHECK(coming_kinds(0, trucks, roster, tasks) == k_coming_products);
    trucks.on_state(truck_msg(7, TruckState{k_truck_parked, {{"/Game/Items/Soda.Soda_C", 24}}}));
    CHECK(coming_kinds(0, trucks, roster, tasks) == k_coming_products); // parked, not unloaded yet
    trucks.on_state(truck_msg(7, TruckState{k_truck_parked, {}}));
    CHECK(coming_kinds(0, trucks, roster, tasks) == 0);
    trucks.on_state(truck_msg(7, TruckState{k_truck_gone, {}}));
    CHECK(coming_kinds(0, trucks, roster, tasks) == 0);
}

TEST(coming_kinds_shows_a_tanker_while_its_driver_delivers)
{
    DeliveryClient trucks;
    CustomerRoster roster;
    CustomerTasks tasks;
    roster.on_spawn(driver(40, 41, k_tanker));
    CHECK(coming_kinds(0, trucks, roster, tasks) == k_coming_fuel); // no task heard yet
    tasks.apply(task(40, "GoToFuelMagazine_C"));
    CHECK(coming_kinds(0, trucks, roster, tasks) == k_coming_fuel);
    tasks.apply(task(40, "GoToHome_C"));
    CHECK(coming_kinds(0, trucks, roster, tasks) == 0);
    tasks.apply(task(40, "GoToFuelMagazine_C"));
    roster.on_gone(40);
    CHECK(coming_kinds(0, trucks, roster, tasks) == 0);
}

TEST(coming_kinds_shows_the_painters_until_they_have_painted)
{
    DeliveryClient trucks;
    CustomerRoster roster;
    CustomerTasks tasks;
    roster.on_spawn(driver(60, 61, k_painters));
    CHECK(coming_kinds(0, trucks, roster, tasks) == k_coming_painting);
    tasks.apply(task(60, "GoToRepaintSpot_C"));
    CHECK(coming_kinds(k_coming_fuel, trucks, roster, tasks) == (k_coming_fuel | k_coming_painting));
    tasks.apply(task(60, "GoToHome_C"));
    CHECK(coming_kinds(0, trucks, roster, tasks) == 0);
    CHECK(coming_kinds(k_coming_painting, trucks, roster, tasks) == k_coming_painting); // the host queued another
}

TEST(coming_kinds_shows_the_garbage_truck_until_it_has_emptied_the_container)
{
    DeliveryClient trucks;
    CustomerRoster roster;
    CustomerTasks tasks;
    roster.on_spawn(driver(70, 71, k_garbage));
    CHECK(coming_kinds(0, trucks, roster, tasks) == k_coming_garbage); // no task heard yet
    tasks.apply(task(70, "GoToGarbage_C"));
    CHECK(coming_kinds(k_coming_painting, trucks, roster, tasks) == (k_coming_painting | k_coming_garbage));
    tasks.apply(task(70, "GoToHome_C"));
    CHECK(coming_kinds(0, trucks, roster, tasks) == 0);
    CHECK(coming_kinds(k_coming_garbage, trucks, roster, tasks) == k_coming_garbage); // the host queued another
}

TEST(coming_kinds_ignores_customer_cars_and_products_drivers)
{
    DeliveryClient trucks;
    CustomerRoster roster;
    CustomerTasks tasks;
    roster.on_spawn(driver(50, 51, "/Game/Blueprints/Vehicles/Car_01.Car_01_C"));
    roster.on_spawn(driver(52, 53, "/Game/Blueprints/Vehicles/ProductsTruck_BP.ProductsTruck_BP_C"));
    tasks.apply(task(52, "GoToMagazine_C"));
    CHECK(coming_kinds(0, trucks, roster, tasks) == 0); // a products truck goes by its cargo
}

TEST(coming_hold_bridges_a_short_gap)
{
    ComingHold h;
    CHECK(h.update(0, 0.0) == 0);
    CHECK(h.update(k_coming_products, 1.0) == k_coming_products);
    CHECK(h.update(0, 2.0) == k_coming_products);
    CHECK(h.update(k_coming_products | k_coming_fuel, 3.0) == (k_coming_products | k_coming_fuel));
    CHECK(h.update(0, 3.0 + ComingHold::k_hold - 0.01) == (k_coming_products | k_coming_fuel));
    CHECK(h.update(0, 3.0 + ComingHold::k_hold) == 0);
    CHECK(h.update(k_coming_garbage, 7.0) == k_coming_garbage);
    CHECK(h.update(0, 7.0 + ComingHold::k_hold - 0.01) == k_coming_garbage);
    h.update(k_coming_fuel, 10.0);
    h.clear();
    CHECK(h.update(0, 10.5) == 0);
}

TEST(delivery_coming_round_trips)
{
    const auto r = decode(encode(Message{DeliveryComingMsg{k_coming_fuel}}));
    const auto* m = r ? std::get_if<DeliveryComingMsg>(&*r) : nullptr;
    CHECK(m && m->queued == k_coming_fuel);
    const auto all = decode(encode(Message{DeliveryComingMsg{k_coming_kinds}}));
    CHECK(all && std::get_if<DeliveryComingMsg>(&*all)->queued == k_coming_kinds);
    const auto garbage = decode(encode(Message{DeliveryComingMsg{k_coming_garbage}}));
    CHECK(garbage && std::get_if<DeliveryComingMsg>(&*garbage)->queued == k_coming_garbage);
    CHECK(!decode(encode(Message{DeliveryComingMsg{16}})).has_value());
}

TEST(queue_text_names_every_kind)
{
    CHECK(queue_text(0) == "products truck not queued, fuel tanker not queued, painters' truck not queued, "
                           "garbage truck not queued");
    CHECK(queue_text(k_coming_fuel | k_coming_painting) ==
          "products truck not queued, fuel tanker queued, painters' truck queued, garbage truck not queued");
    CHECK(queue_text(k_coming_garbage) ==
          "products truck not queued, fuel tanker not queued, painters' truck not queued, garbage truck queued");
}
