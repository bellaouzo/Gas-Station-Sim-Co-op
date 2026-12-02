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
        s.paint_colors = {PaintColor{"Color", 0.8f, 0.1f, 0.1f, 1.f}};
        s.paint_scalars = {PaintScalar{"BareMetal_Brightness", 0.5f}};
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
    bad.paint_colors[0].name.clear();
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
    CHECK(driver && driver->vehicle == k_no_entity && driver->vehicle_class.empty() && driver->paint_colors.empty());

    CHECK_EQ(roster.remove(0x3000), NetId{52});
    const auto snap = roster.snapshot();
    CHECK(snap.size() == 1 && snap[0].id == 50);
    CHECK(decode(encode(snap[0])).has_value());  // a carless snapshot entry is still a valid message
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
    roster.on_gone(99);  // unknown ids are ignored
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
    const auto flags = decode(encode(AiTransformsMsg{1, 0.0, {AiPose{4, {}, {}, k_pose_hidden | k_pose_in_vehicle | k_pose_anim_ground}}}));
    CHECK(flags && std::get<AiTransformsMsg>(*flags).poses[0].flags == (k_pose_hidden | k_pose_in_vehicle | k_pose_anim_ground));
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
