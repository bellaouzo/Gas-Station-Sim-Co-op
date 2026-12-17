#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/CustomerRoster.h"
#include "core/sync/CustomerTasks.h"

#include <limits>
#include <string>
#include <variant>
#include <vector>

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
        s.paint_colors = {PaintColor{"Color", 0.8f, 0.1f, 0.1f, 1.f}};
        s.paint_scalars = {PaintScalar{"BareMetal_Brightness", 0.5f}};
        s.vehicle_setup = 1;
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
        CHECK(m.paint_colors.size() == 1 && m.paint_colors[0].name == "Color" && m.paint_colors[0].g == 0.1f);
        CHECK(m.paint_scalars.size() == 1 && m.paint_scalars[0].value == 0.5f);
        CHECK(m.vehicle_setup == 1);
    }
    CHECK(decode(encode(CustomerGoneMsg{4})).has_value());

    CustomerSpawnMsg bad = s;
    bad.id = k_no_entity;
    CHECK(!decode(encode(bad)).has_value());
    bad = s;
    bad.vehicle = bad.id;
    CHECK(!decode(encode(bad)).has_value());
    bad = s;
    bad.vehicle_setup = k_max_vehicle_setup + 1;
    CHECK(!decode(encode(bad)).has_value());
    bad = s;
    bad.character_class.clear();
    CHECK(!decode(encode(bad)).has_value());
    bad = s;
    bad.paint_colors[0].name.clear();
    CHECK(!decode(encode(bad)).has_value());
    bad = s;
    bad.vehicle_class.clear(); // a car id without a car class
    CHECK(!decode(encode(bad)).has_value());
    CHECK(!decode(encode(CustomerGoneMsg{k_no_entity})).has_value());
}

TEST(customers_host_announces_each_customer_once)
{
    CustomerRoster roster;
    Ids ids;
    const auto first = roster.add(0x1000, 0x2000, spawn_desc(true), std::ref(ids));
    CHECK(first && first->id == 50 && first->vehicle == 51);
    CHECK(!roster.add(0x1000, 0x2000, spawn_desc(true), std::ref(ids)).has_value()); // StartAI fires twice

    const auto walker = roster.add(0x3000, 0, spawn_desc(true), std::ref(ids));
    CHECK(walker && walker->vehicle == k_no_entity && walker->vehicle_class.empty());

    const auto passenger = roster.add(0x4000, 0x2000, spawn_desc(true), std::ref(ids));
    CHECK(passenger && passenger->vehicle == 51); // same car, same id
    CHECK_EQ(roster.customers(), std::size_t{3});
    CHECK(!roster.add(0, 0, spawn_desc(false), std::ref(ids)).has_value());
}

TEST(customers_host_sends_a_late_car_once)
{
    CustomerRoster roster;
    Ids ids;
    roster.add(0x1000, 0, spawn_desc(true), std::ref(ids)); // customer 50, its Vehicle not set yet
    CHECK(roster.on_foot(0x1000));
    CHECK(!roster.add_vehicle(0x1000, 0, spawn_desc(true), std::ref(ids)).has_value());

    const auto late = roster.add_vehicle(0x1000, 0x2000, spawn_desc(true), std::ref(ids));
    CHECK(late && late->id == 50 && late->vehicle == 51 && late->vehicle_class == k_car);
    CHECK(late && late->vehicle_setup == 1 && late->paint_colors.size() == 1 && late->vehicle_pos.x == 110.f);
    CHECK(late && decode(encode(*late)).has_value());
    CHECK(!roster.on_foot(0x1000));
    CHECK(!roster.add_vehicle(0x1000, 0x2000, spawn_desc(true), std::ref(ids)).has_value());
    CHECK_EQ(roster.id_of(0x2000), NetId{51});
    const auto snap = roster.snapshot();
    CHECK(snap.size() == 1 && snap[0].vehicle == 51); // a joiner gets the car too

    // A passenger whose car is already known keeps that car's id.
    roster.add(0x3000, 0, spawn_desc(false), std::ref(ids)); // 52
    const auto passenger = roster.add_vehicle(0x3000, 0x2000, spawn_desc(true), std::ref(ids));
    CHECK(passenger && passenger->vehicle == 51);

    // Customers that came by car, whose car has since gone, or that are unknown get nothing.
    roster.add(0x4000, 0x5000, spawn_desc(true), std::ref(ids)); // 53, car 54
    CHECK(!roster.on_foot(0x4000));
    CHECK(!roster.add_vehicle(0x4000, 0x6000, spawn_desc(true), std::ref(ids)).has_value());
    roster.remove(0x5000);
    CHECK(!roster.add_vehicle(0x4000, 0x6000, spawn_desc(true), std::ref(ids)).has_value());
    CHECK(!roster.add_vehicle(0x9999, 0x6000, spawn_desc(true), std::ref(ids)).has_value());

    roster.add(0x7000, 0, spawn_desc(false), std::ref(ids)); // 55
    roster.remove(0x7000);
    CHECK(!roster.on_foot(0x7000));
}

TEST(customers_host_reports_gone_actors_and_snapshots_the_rest)
{
    CustomerRoster roster;
    Ids ids;
    roster.add(0x1000, 0x2000, spawn_desc(true), std::ref(ids)); // customer 50, car 51
    roster.add(0x3000, 0, spawn_desc(false), std::ref(ids));     // customer 52

    CHECK_EQ(roster.remove(0x2000), NetId{51}); // car drove off first
    CHECK_EQ(roster.remove(0x2000), k_no_entity);
    CHECK_EQ(roster.remove(0x9999), k_no_entity);
    const auto* driver = roster.find(50);
    CHECK(driver && driver->vehicle == k_no_entity && driver->vehicle_class.empty() && driver->paint_colors.empty());

    CHECK_EQ(roster.remove(0x3000), NetId{52});
    const auto snap = roster.snapshot();
    CHECK(snap.size() == 1 && snap[0].id == 50);
    CHECK(decode(encode(snap[0])).has_value()); // a carless snapshot entry is still a valid message
    CHECK_EQ(roster.handles().size(), std::size_t{1});
    CHECK_EQ(roster.id_of(0x1000), NetId{50});
    CHECK_EQ(roster.id_of(0x3000), k_no_entity);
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
    roster.on_gone(99); // unknown ids are ignored
}

TEST(customers_transforms_round_trip_and_reject_id_zero)
{
    AiTransformsMsg m{42, 100.25, {AiPose{7, {1.f, 2.f, 3.f}, {0.f, 45.f, 0.f}}}};
    const auto back = decode(encode(m));
    CHECK(back.has_value());
    if (back)
    {
        const auto& t = std::get<AiTransformsMsg>(*back);
        CHECK(t.seq == 42 && t.time == 100.25 && t.poses.size() == 1);
        CHECK(t.poses[0].id == 7 && t.poses[0].pos.z == 3.f && t.poses[0].rot.yaw == 45.f);
    }
    m.poses.push_back(AiPose{k_no_entity, {}, {}});
    CHECK(!decode(encode(m)).has_value());
}

TEST(customers_transforms_split_into_packets_below_the_fragment_size)
{
    AiTransformsMsg m{9, 3.5, {}};
    for (NetId id = 1; id <= 100; ++id)
    {
        m.poses.push_back(AiPose{id, {1.f, 2.f, 3.f}, {0.f, 90.f, 0.f}, k_pose_hidden});
    }
    const auto parts = split_transforms(m);
    CHECK_EQ(parts.size(), std::size_t{3});
    NetId next = 1;
    for (const auto& part : parts)
    {
        CHECK(part.seq == 9 && part.time == 3.5);
        CHECK(part.poses.size() <= k_max_poses_per_packet);
        CHECK(encode(part).size() < 1364);
        for (const auto& p : part.poses)
        {
            CHECK_EQ(p.id, next++);
        }
    }
    CHECK_EQ(next, NetId{101});
    CHECK(split_transforms(AiTransformsMsg{}).empty());
}

TEST(customers_snaps_round_trip_split_and_check)
{
    const AiSnapMsg m{42, 100.25, {AiPose{7, {1.f, 2.f, 3.f}, {0.f, 45.f, 0.f}}}};
    const auto back = decode(encode(m));
    CHECK(back.has_value());
    if (back)
    {
        const auto& s = std::get<AiSnapMsg>(*back);
        CHECK(s.seq == 42 && s.time == 100.25 && s.poses.size() == 1);
        CHECK(s.poses[0].id == 7 && s.poses[0].pos.z == 3.f && s.poses[0].rot.yaw == 45.f);
    }
    CHECK(!decode(encode(AiSnapMsg{1, 2.0, {AiPose{k_no_entity, {}, {}}}})).has_value());
    CHECK(!decode(encode(AiSnapMsg{1, 2.0, {}})).has_value());
    CHECK(!decode(encode(AiSnapMsg{1, -1.0, m.poses})).has_value());

    AiSnapMsg many{9, 3.5, {}};
    for (NetId id = 1; id <= 45; ++id)
    {
        many.poses.push_back(AiPose{id, {1.f, 2.f, 3.f}, {0.f, 90.f, 0.f}});
    }
    CHECK(!decode(encode(many)).has_value());
    const auto parts = split_snaps(many);
    CHECK_EQ(parts.size(), std::size_t{2});
    for (const auto& part : parts)
    {
        CHECK(part.seq == 9 && part.time == 3.5 && decode(encode(part)).has_value());
    }
    CHECK(split_snaps(AiSnapMsg{}).empty());
}

TEST(customers_pose_flags_and_anims_round_trip)
{
    const auto t = decode(encode(AiTransformsMsg{1, 2.0, {AiPose{9, {}, {}, k_pose_hidden}}}));
    CHECK(t && std::get<AiTransformsMsg>(*t).poses[0].flags == k_pose_hidden);

    const auto a = decode(encode(CustomerAnimMsg{9, CustomerAnimKind::Dialog, 4}));
    CHECK(a.has_value());
    if (a)
    {
        const auto& m = std::get<CustomerAnimMsg>(*a);
        CHECK(m.id == 9 && m.kind == CustomerAnimKind::Dialog && m.anim == 4);
    }
    CHECK(!decode(encode(CustomerAnimMsg{k_no_entity, CustomerAnimKind::Action, 1})).has_value());
    CHECK(!decode(encode(CustomerAnimMsg{9, static_cast<CustomerAnimKind>(3), 1})).has_value());
}

TEST(customers_montages_round_trip_and_reject_missing_names)
{
    const CustomerMontageMsg m{4, "CharacterMesh0", "/Game/Anims/CarEnter.CarEnter", 1.25f, 0.5f};
    const auto back = decode(encode(m));
    CHECK(back.has_value());
    if (back)
    {
        const auto& b = std::get<CustomerMontageMsg>(*back);
        CHECK(b.id == 4 && b.mesh == m.mesh && b.montage == m.montage && b.rate == 1.25f && b.start == 0.5f);
    }
    CHECK(!decode(encode(CustomerMontageMsg{4, "", m.montage, 1.f, 0.f})).has_value());
    CHECK(!decode(encode(CustomerMontageMsg{4, m.mesh, "", 1.f, 0.f})).has_value());
    const auto flags = decode(
        encode(AiTransformsMsg{1, 0.0, {AiPose{4, {}, {}, k_pose_hidden | k_pose_in_vehicle | k_pose_anim_ground}}}));
    CHECK(flags &&
          std::get<AiTransformsMsg>(*flags).poses[0].flags == (k_pose_hidden | k_pose_in_vehicle | k_pose_anim_ground));
}

TEST(customers_pose_flags_carry_the_movement_type)
{
    const std::uint8_t vehicle = 1;
    const auto flags = static_cast<std::uint8_t>(k_pose_in_vehicle | (vehicle << k_pose_movement_shift));
    const auto t = decode(encode(AiTransformsMsg{1, 0.0, {AiPose{4, {}, {}, flags}}}));
    CHECK(t.has_value());
    if (t)
    {
        const auto got = std::get<AiTransformsMsg>(*t).poses[0].flags;
        CHECK_EQ((got & k_pose_movement_mask) >> k_pose_movement_shift, 1);
        CHECK((got & k_pose_anim_flags) == 0);
    }
}

TEST(customers_task_message_round_trips_and_rejects_bad_ones)
{
    const CustomerTaskMsg task{51, "GoToCash_C", 7, k_host_player, 1, 13.5f};
    const auto decoded = decode(encode(task));
    CHECK(decoded.has_value());
    const auto* t = decoded ? std::get_if<CustomerTaskMsg>(&*decoded) : nullptr;
    CHECK(t != nullptr);
    if (t)
    {
        CHECK(t->id == 51 && t->task == "GoToCash_C" && t->target == 7);
        CHECK(t->assistant == k_host_player && t->result == 1 && t->fuel == 13.5f);
    }
    CHECK(!decode(encode(CustomerTaskMsg{0, "GoToCash_C", 7, 0, 0})).has_value());
    CHECK(!decode(encode(CustomerTaskMsg{51, "", 7, 0, 0})).has_value());
    CHECK(!decode(encode(CustomerTaskMsg{51, "GoToCash_C", 7, 0, 3})).has_value());
    CHECK(!decode(encode(CustomerTaskMsg{51, "TakeFuel_C", 7, 0, 0, -1.f})).has_value());
}

TEST(customers_task_stages_follow_the_task_class)
{
    CHECK(stage_of("GoToCash_C") == CustomerStage::Paying);
    CHECK(stage_of("TakeFuel_C") == CustomerStage::Fueling);
    CHECK(stage_of("GoToHome_C") == CustomerStage::Travelling);
    CHECK(stage_of("TakeSoftDrink_C") == CustomerStage::Shopping);
    CHECK(stage_of("DLC_Airstrip_TakeHat_R2_C") == CustomerStage::Shopping);
    CHECK(stage_of("GoRelaxCustomer_C") == CustomerStage::Waiting);
    CHECK(stage_of("TakeToilet_C") == CustomerStage::Other);
    CHECK(stage_of("None") == CustomerStage::Other);
}

TEST(customers_tasks_report_changes_once_and_order_each_station)
{
    CustomerTasks tasks;
    CHECK(tasks.observe({51, "TakeFood_C", 3, 0, 2}));
    CHECK(!tasks.observe({51, "TakeFood_C", 3, 0, 2})); // unchanged
    CHECK(tasks.observe({52, "GoToCash_C", 7, 0, 2}));
    CHECK(tasks.observe({51, "GoToCash_C", 7, 0, 2})); // queues behind 52
    CHECK(tasks.observe({53, "GoToCash_C", 7, 0, 2}));
    const std::vector<NetId> queue{52, 51, 53};
    CHECK(tasks.at(7) == queue);

    CHECK(tasks.observe({52, "GoToCash_C", 7, k_host_player, 2})); // served; keeps its place
    CHECK(tasks.at(7) == queue);
    CHECK(tasks.find(52) && tasks.find(52)->assistant == k_host_player);

    tasks.forget(52);
    const std::vector<NetId> rest{51, 53};
    CHECK(tasks.at(7) == rest);
    CHECK(tasks.at(0).empty());
    CHECK_EQ(tasks.snapshot().size(), std::size_t{2});
    CHECK_EQ(tasks.count(CustomerStage::Paying), std::size_t{2});
    CHECK(tasks.observe({60, "TakeFuel_C", 9, 0, 2}));
    CHECK_EQ(tasks.count(CustomerStage::Fueling), std::size_t{1});
    CHECK_EQ(tasks.count(CustomerStage::Shopping), std::size_t{0});
    CHECK(tasks.observe({61, "GoToCarWash_C", 0, 0, 2}));
    CHECK(tasks.observe({62, "GoToCarRepair_C", 0, 0, 2}));
    CHECK_EQ(tasks.count(CustomerStage::Service), std::size_t{2});
    CHECK_EQ(tasks.count_task("GoToCarWash_C"), std::size_t{1});
    CHECK_EQ(tasks.count_task("GoToCash_C"), std::size_t{2});
    const std::vector<NetId> repair{62};
    CHECK(tasks.with_task("GoToCarRepair_C") == repair);
    CHECK(tasks.observe({63, "GoToCarRepair_C", 0, 0, 2}));
    const std::vector<NetId> two{62, 63};
    CHECK(tasks.with_task("GoToCarRepair_C") == two);
    CHECK(tasks.observe({62, "GoToHome_C", 0, 0, 0})); // repaired and leaving
    const std::vector<NetId> one{63};
    CHECK(tasks.with_task("GoToCarRepair_C") == one);

    // the HUD lines count only customers that reached their station
    CHECK_EQ(tasks.count_arrived(CustomerStage::Paying), std::size_t{0});
    CHECK(tasks.observe({51, "GoToCash_C", 7, 0, 2, 0.f, true}));
    CHECK(!tasks.observe({51, "GoToCash_C", 7, 0, 2, 0.f, true}));
    CHECK_EQ(tasks.count_arrived(CustomerStage::Paying), std::size_t{1});
    CHECK_EQ(tasks.count(CustomerStage::Paying), std::size_t{2});
    CHECK(tasks.observe({60, "TakeFuel_C", 9, 0, 2, 0.f, true}));
    CHECK_EQ(tasks.count_arrived(CustomerStage::Fueling), std::size_t{1});
    CHECK(tasks.observe({60, "GoToHome_C", 0, 0, 0}));
    CHECK_EQ(tasks.count_arrived(CustomerStage::Fueling), std::size_t{0});
    CHECK(tasks.with_task("Nothing_C").empty());
}

TEST(customers_checkout_messages_round_trip_and_reject_bad_ones)
{
    const CheckoutBasketMsg basket{7, 51, {{"/Game/Blueprints/Items/Food/Food_1.Food_1_C", 3}}};
    const auto b = decode(encode(basket));
    const auto* bm = b ? std::get_if<CheckoutBasketMsg>(&*b) : nullptr;
    CHECK(bm != nullptr);
    if (bm)
    {
        CHECK(bm->station == 7 && bm->customer == 51 && bm->items.size() == 1);
        CHECK(bm->items.size() == 1 && bm->items[0].amount == 3 &&
              bm->items[0].item_class == basket.items[0].item_class);
    }
    CHECK(!decode(encode(CheckoutBasketMsg{0, 51, {}})).has_value());
    CHECK(!decode(encode(CheckoutBasketMsg{7, 51, {{"/Game/X.X_C", 0}}})).has_value());
    CHECK(!decode(encode(CheckoutBasketMsg{7, 51, {{"", 2}}})).has_value());

    const auto r = decode(encode(CheckoutResultMsg{7, 51, 0, 12.32f}));
    const auto* rm = r ? std::get_if<CheckoutResultMsg>(&*r) : nullptr;
    CHECK(rm != nullptr && rm->station == 7 && rm->customer == 51 && rm->result == 0 && rm->money == 12.32f);
    CHECK(!decode(encode(CheckoutResultMsg{7, 0, 0, 1.f})).has_value());
    CHECK(!decode(encode(CheckoutResultMsg{7, 51, 3, 1.f})).has_value());
    CHECK(!decode(encode(CheckoutResultMsg{7, 51, 0, -1.f})).has_value());
    CHECK(!decode(encode(CheckoutResultMsg{7, 51, 0, k_max_checkout_money * 2})).has_value());
}

TEST(customers_messages_reject_out_of_range_values)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    auto rejected = [](const Message& m) { return !decode(encode(m)).has_value(); };
    CustomerSpawnMsg spawn{3, k_no_entity, "C"};
    CHECK(!rejected(spawn));
    spawn.vehicle_class = "V"; // a car class without a car id
    CHECK(rejected(spawn));
    spawn = CustomerSpawnMsg{3, 4, "C", "V"};
    spawn.paint_scalars = {PaintScalar{"S", 1.f}, PaintScalar{"", 1.f}};
    CHECK(rejected(spawn));
    spawn.paint_scalars.clear();
    spawn.vehicle_rot.roll = inf;
    CHECK(rejected(spawn));
    spawn.vehicle_rot = {};
    spawn.vehicle_pos.z = -3e6f;
    CHECK(rejected(spawn));
    CHECK(rejected(AiTransformsMsg{1, -0.5, {}}));
    CHECK(!rejected(AiTransformsMsg{1, 0.0, {}}));
    CHECK(rejected(CustomerAnimMsg{9, static_cast<CustomerAnimKind>(0), 1}));
    CHECK(rejected(CustomerMontageMsg{k_no_entity, "M", "/A"}));
    CHECK(!rejected(CustomerMontageMsg{4, "M", "/A", nan, nan}));
    CHECK(rejected(CustomerTaskMsg{51, "T", 7, 0, 0, nan}));
    CHECK(rejected(CustomerTaskMsg{51, "T", 7, 0, 0, k_max_fuel_amount * 2}));
    CHECK(!rejected(CustomerTaskMsg{51, "T", k_no_entity, k_no_player, k_task_result_max, k_max_fuel_amount}));
    CHECK(rejected(CheckoutBasketMsg{7, 0, {}}));
    CHECK(rejected(CheckoutBasketMsg{7, 51, {{"A", -1}}}));
    CHECK(rejected(CheckoutResultMsg{0, 51, 0, 1.f}));
    CHECK(rejected(CheckoutResultMsg{7, 51, 0, nan}));
}

TEST(customers_tasks_revision_moves_only_with_a_change)
{
    CustomerTasks tasks;
    const auto start = tasks.revision();
    tasks.clear();
    tasks.forget(51);
    CHECK_EQ(tasks.revision(), start);
    tasks.observe({51, "TakeFood_C", 3, 0, 2});
    const auto added = tasks.revision();
    CHECK(added != start);
    tasks.observe({51, "TakeFood_C", 3, 0, 2});
    CHECK_EQ(tasks.revision(), added);
    tasks.observe({51, "GoToCash_C", 7, 0, 2});
    const auto changed = tasks.revision();
    CHECK(changed != added);
    tasks.forget(51);
    const auto forgotten = tasks.revision();
    CHECK(forgotten != changed);
    tasks.observe({52, "GoToCash_C", 7, 0, 2});
    const auto again = tasks.revision();
    tasks.clear();
    CHECK(tasks.revision() != again);
}
