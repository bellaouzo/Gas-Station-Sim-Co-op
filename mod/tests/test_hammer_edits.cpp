#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/sync/HammerEditSync.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

using RoofEdits = HammerEditSync<std::string, std::string>;
using QueueEdits = HammerEditSync<NetId, std::vector<QueuePoint>>;

const std::string k_roof = "roof";
const std::string k_wood = "Roof_GableWood_Level_3";
const std::string k_red = "Roof_GableWood_Mat14_Level_3";

std::vector<QueuePoint> queue(float x, std::size_t count = 3)
{
    std::vector<QueuePoint> out;
    for (std::size_t i = 0; i < count; ++i)
    {
        out.push_back(QueuePoint{{x + 100.f * static_cast<float>(i), 50.f, 10.f}, {0.f, 90.f, 0.f}});
    }
    return out;
}

} // namespace

TEST(hammer_edit_first_reading_is_only_remembered)
{
    RoofEdits s;
    s.touched(k_roof, 0.0);
    CHECK(!s.seen(k_roof, k_wood, 0.0));
    CHECK_EQ(s.known(k_roof).value_or(""), k_wood);
}

TEST(hammer_edit_a_change_while_the_hammer_had_it_open_is_the_players)
{
    RoofEdits s;
    s.seen(k_roof, k_wood, 0.0);
    s.touched(k_roof, 1.0);
    CHECK(s.seen(k_roof, k_red, 2.0));
    // Seen once only.
    CHECK(!s.seen(k_roof, k_red, 2.5));
    CHECK_EQ(s.known(k_roof).value_or(""), k_red);
}

TEST(hammer_edit_a_change_without_the_hammer_is_not_reported)
{
    RoofEdits s;
    s.seen(k_roof, k_wood, 0.0);
    // A building upgrade moves the roof to its next level by itself.
    CHECK(!s.seen(k_roof, "Roof_GableWood_Level_4", 1.0));
    // The hammer had it open too long ago.
    s.touched(k_roof, 2.0);
    CHECK(!s.seen(k_roof, k_red, 2.0 + RoofEdits::k_touch_window + 1.0));
}

TEST(hammer_edit_the_mods_own_change_is_not_reported)
{
    RoofEdits s;
    s.seen(k_roof, k_wood, 0.0);
    s.touched(k_roof, 1.0);
    s.applying(k_roof, 1.0);
    CHECK(!s.seen(k_roof, k_red, 1.5));
    // The mark is used up by that change.
    CHECK(s.seen(k_roof, k_wood, 2.0));
}

TEST(hammer_edit_client_follows_the_host_a_few_times_then_stops)
{
    RoofEdits s;
    CHECK(!s.due(k_roof, k_wood).has_value());
    s.on_host(k_roof, k_red);
    CHECK(!s.due(k_roof, k_red).has_value());
    for (int i = 0; i < RoofEdits::k_max_tries; ++i)
    {
        CHECK_EQ(s.due(k_roof, k_wood).value_or(""), k_red);
    }
    CHECK(!s.due(k_roof, k_wood).has_value());
    // A new value from the host starts over.
    s.on_host(k_roof, k_wood);
    CHECK_EQ(s.due(k_roof, k_red).value_or(""), k_wood);
}

TEST(hammer_edit_a_made_value_is_not_undone_later)
{
    RoofEdits s;
    s.on_host(k_roof, k_red);
    CHECK(s.due(k_roof, k_wood).has_value());
    s.made(k_roof);
    // The client's own upgrade later moves the roof to the next level; that isn't put back.
    CHECK(!s.due(k_roof, "Roof_GableWood_Mat14_Level_4").has_value());
    CHECK_EQ(s.host_value(k_roof).value_or(""), k_red);
}

TEST(hammer_edit_queue_points_compare_within_a_tolerance)
{
    const auto a = queue(0.f);
    auto b = a;
    b[1].pos.x += 0.4f;
    b[2].rot.yaw += 0.2f;
    CHECK(same_value(a, b));
    b[1].pos.x += 5.f;
    CHECK(!same_value(a, b));
    CHECK(!same_value(a, queue(0.f, 4)));
    // The same turn spelled another way.
    auto c = a;
    c[0].rot = {0.f, -270.f, 0.f};
    CHECK(same_value(a, c));
}

TEST(hammer_edit_queue_edits_keyed_by_register)
{
    QueueEdits s;
    s.seen(NetId{4}, queue(0.f), 0.0);
    s.seen(NetId{5}, queue(500.f), 0.0);
    s.touched(NetId{5}, 1.0);
    CHECK(!s.seen(NetId{4}, queue(10.f), 1.5));
    CHECK(s.seen(NetId{5}, queue(510.f), 1.5));
    CHECK_EQ(s.all_known().size(), std::size_t{2});
}

TEST(hammer_edit_roof_levels_by_name)
{
    CHECK(is_roof_level("Roof_GableWood_Level_2"));
    CHECK(is_roof_level("roof_Valentines_Day_Level_5"));
    CHECK(is_roof_level("/Game/Maps/Sublevels/GasStation_Levels/RoofLevels/Roof_GableWood_Level_1"));
    CHECK(!is_roof_level("Barn_Roof_lvl3"));
    CHECK(!is_roof_level("Roof_"));
    CHECK(!is_roof_level("GasStation_lvl1_Addon"));
    CHECK_EQ(std::string(floor_tag(0)), std::string("GasStationFloor"));
    CHECK_EQ(std::string(floor_tag(1)), std::string("ToiletFloor"));
}

TEST(hammer_edit_action_args_round_trip)
{
    const auto roof = decode_roof_arg(encode_roof_arg(RoofLevelMsg{k_red}));
    CHECK(roof.has_value() && roof->level == k_red);
    CHECK(!decode_roof_arg(encode_roof_arg(RoofLevelMsg{""})).has_value());
    CHECK(!decode_roof_arg(encode_roof_arg(RoofLevelMsg{"/Game/Maps/Roof"})).has_value());

    const FloorMaterialMsg floor{1, "/Game/Materials/MI_Floor_Tiles.MI_Floor_Tiles"};
    const auto back = decode_floor_arg(encode_floor_arg(floor));
    CHECK(back.has_value() && back->kind == 1 && back->material == floor.material);
    const FloorMaterialMsg bad_kind{2, floor.material};
    const FloorMaterialMsg bad_path{0, "MI_Floor"};
    CHECK(!decode_floor_arg(encode_floor_arg(bad_kind)).has_value());
    CHECK(!decode_floor_arg(encode_floor_arg(bad_path)).has_value());

    const auto points = decode_queue_arg(encode_queue_arg(queue(0.f, 14)));
    CHECK(points.has_value() && points->size() == 14 && same_value(*points, queue(0.f, 14)));
    CHECK(!decode_queue_arg(encode_queue_arg({})).has_value());
    auto bad = queue(0.f);
    bad[0].pos.z = 1e9f;
    CHECK(!decode_queue_arg(encode_queue_arg(bad)).has_value());
}

TEST(hammer_edit_messages_reject_bad_values)
{
    CHECK(RoofLevelMsg{k_wood}.valid());
    const RoofLevelMsg too_long_name{std::string(200, 'a')};
    CHECK(!too_long_name.valid());
    const QueuePointsMsg good{NetId{3}, queue(0.f)};
    const QueuePointsMsg nobody{k_no_entity, queue(0.f)};
    const QueuePointsMsg empty{NetId{3}, {}};
    const QueuePointsMsg too_long{NetId{3}, queue(0.f, k_max_queue_points + 1)};
    CHECK(good.valid());
    CHECK(!nobody.valid());
    CHECK(!empty.valid());
    CHECK(!too_long.valid());
    const Bytes bytes = encode(QueuePointsMsg{NetId{3}, queue(0.f, 14)});
    const auto msg = decode(bytes);
    CHECK(msg.has_value() && std::holds_alternative<QueuePointsMsg>(*msg));
}
