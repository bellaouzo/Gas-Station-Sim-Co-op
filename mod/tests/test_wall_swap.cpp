#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/sync/WallSwapSync.h"

#include <set>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_door = "/Game/Maps/GasStation_lvl1_Addon.GasStation_lvl1_Addon:PersistentLevel.GasStation_door33";
const std::string k_pillar =
    "/Game/Maps/GasStation_lvl1_Addon.GasStation_lvl1_Addon:PersistentLevel.GasStation_fillar8";

WallLook part(const std::string& name, const std::string& material = "")
{
    return WallLook{
        "/Game/Parts/" + name + "." + name + "_C", "/Game/Meshes/SM_" + name + ".SM_" + name, material, "", {}};
}

WallSeen at(const std::string& slot, EntityHandle handle, const WallLook& look, bool changed = false)
{
    return WallSeen{slot, handle, changed, look};
}

} // namespace

TEST(wall_swap_first_scan_and_new_places_are_only_remembered)
{
    WallSwapSync s;
    s.touched(k_door, 0.0);
    CHECK(s.scan({at(k_door, 1, part("Wall"))}, 0.0).empty());
    // A level streaming in brings a place not seen before, already changed by its save.
    CHECK(s.scan({at(k_door, 1, part("Wall")), at(k_pillar, 7, part("Window"), true)}, 0.5).empty());
}

TEST(wall_swap_a_new_part_the_hammer_had_open_is_the_players)
{
    WallSwapSync s;
    s.scan({at(k_door, 1, part("Wall")), at(k_pillar, 2, part("Pillar"))}, 0.0);
    s.touched(k_door, 1.0);
    const auto changes = s.scan({at(k_door, 3, part("Window"), true), at(k_pillar, 2, part("Pillar"))}, 1.5);
    CHECK_EQ(changes.size(), std::size_t{1});
    CHECK_EQ(changes[0].slot, k_door);
    CHECK_EQ(changes[0].handle, EntityHandle{3});
    // Seen once only.
    CHECK(s.scan({at(k_door, 3, part("Window"), true), at(k_pillar, 2, part("Pillar"))}, 2.0).empty());
}

TEST(wall_swap_a_place_that_was_gone_for_a_scan_is_only_remembered)
{
    WallSwapSync s;
    s.scan({at(k_door, 1, part("Wall")), at(k_pillar, 2, part("Pillar"))}, 0.0);
    s.touched(k_door, 0.4);
    // Its level streamed out and back in with the save's changed part.
    CHECK(s.scan({at(k_pillar, 2, part("Pillar"))}, 0.5).empty());
    CHECK(s.scan({at(k_door, 3, part("Window"), true), at(k_pillar, 2, part("Pillar"))}, 1.0).empty());
    // From here it is watched again.
    s.touched(k_door, 1.2);
    CHECK_EQ(s.scan({at(k_door, 4, part("Wall"), true), at(k_pillar, 2, part("Pillar"))}, 1.5).size(), std::size_t{1});
}

TEST(wall_swap_a_place_listed_twice_compares_with_the_scan_before)
{
    WallSwapSync s;
    s.scan({at(k_pillar, 2, part("Pillar"))}, 0.0);
    s.touched(k_door, 0.1);
    s.touched(k_pillar, 0.1);
    // New and listed twice: still only remembered.
    CHECK(
        s.scan({at(k_door, 5, part("Wall"), true), at(k_door, 6, part("Wall"), true), at(k_pillar, 2, part("Pillar"))},
               0.5)
            .empty());
    // Known and listed twice: each is compared with the handle of the scan before, and the last one stays.
    s.touched(k_pillar, 0.9);
    const auto changes = s.scan(
        {at(k_door, 6, part("Wall"), true), at(k_pillar, 2, part("Pillar")), at(k_pillar, 9, part("Wall"), true)}, 1.0);
    CHECK_EQ(changes.size(), std::size_t{1});
    CHECK_EQ(changes[0].handle, EntityHandle{9});
    CHECK(s.scan({at(k_door, 6, part("Wall"), true), at(k_pillar, 9, part("Wall"), true)}, 1.5).empty());
}

TEST(wall_swap_a_change_without_the_hammer_is_not_reported)
{
    WallSwapSync s;
    s.scan({at(k_door, 1, part("Wall"))}, 0.0);
    // A save load replacing a level wall: no hammer had it open.
    CHECK(s.scan({at(k_door, 2, part("Window"), true)}, 0.5).empty());
    // The hammer had it open too long ago.
    s.touched(k_door, 1.0);
    CHECK(s.scan({at(k_door, 3, part("Door"), true)}, 1.0 + WallSwapSync::k_touch_window + 1.0).empty());
    // Not marked changed: not a hammer swap.
    s.touched(k_door, 10.0);
    CHECK(s.scan({at(k_door, 4, part("Wall"), false)}, 10.5).empty());
}

TEST(wall_swap_the_mods_own_replacement_is_not_reported)
{
    WallSwapSync s;
    s.scan({at(k_door, 1, part("Wall"))}, 0.0);
    s.touched(k_door, 0.2); // the player looked at it, then another player's change arrived
    s.applying(k_door, 0.3);
    CHECK(s.scan({at(k_door, 2, part("Window"), true)}, 0.5).empty());
    // The mark is used up: the player's own change after that is reported.
    s.touched(k_door, 1.0);
    CHECK_EQ(s.scan({at(k_door, 3, part("Door"), true)}, 1.5).size(), std::size_t{1});
}

TEST(wall_swap_client_follows_the_host_part)
{
    WallSwapSync s;
    const std::vector<WallSeen> here{at(k_door, 1, part("Wall")), at(k_pillar, 2, part("Pillar"))};
    CHECK(s.due(here, {}).empty());
    s.on_host(k_door, part("Window"));
    s.on_host(k_pillar, part("Pillar"));
    const auto due = s.due(here, {});
    CHECK_EQ(due.size(), std::size_t{1});
    CHECK_EQ(due[0].first, k_door);
    CHECK(same_part(due[0].second, part("Window")));
    // The same part with other paint is not a difference.
    WallLook painted = part("Window");
    painted.sides.push_back(WallSidePaint{0, WallPaint{10.f, 100.f, 1.f, 0.f, 0.f, 1.f, 0, ""}});
    CHECK(s.due({at(k_door, 5, painted, true)}, {}).empty());
}

TEST(wall_swap_client_waits_while_its_hammer_has_the_wall_open)
{
    WallSwapSync s;
    s.on_host(k_door, part("Window"));
    const std::vector<WallSeen> here{at(k_door, 1, part("Wall"))};
    CHECK(s.due(here, {k_door}).empty());
    CHECK_EQ(s.due(here, {}).size(), std::size_t{1});
}

TEST(wall_swap_client_gives_up_after_a_few_tries)
{
    WallSwapSync s;
    s.on_host(k_door, part("Window"));
    const std::vector<WallSeen> here{at(k_door, 1, part("Wall"))};
    for (int i = 0; i < WallSwapSync::k_max_tries; ++i)
    {
        CHECK_EQ(s.due(here, {}).size(), std::size_t{1});
    }
    CHECK(s.due(here, {}).empty());
    // A new part from the host starts again.
    s.on_host(k_door, part("Door"));
    CHECK_EQ(s.due(here, {}).size(), std::size_t{1});
}

TEST(wall_swap_client_stops_once_the_part_is_made)
{
    WallSwapSync s;
    s.on_host(k_door, part("Window", "/Game/M_A.M_A"));
    const std::vector<WallSeen> here{at(k_door, 1, part("Wall"))};
    CHECK_EQ(s.due(here, {}).size(), std::size_t{1});
    s.made(k_door);
    // The new part reads back without the host's material, but it isn't made again.
    CHECK(s.due({at(k_door, 2, part("Window"))}, {}).empty());
    s.on_host(k_door, part("Door"));
    CHECK_EQ(s.due(here, {}).size(), std::size_t{1});
}

TEST(wall_swap_own_change_is_not_put_back)
{
    WallSwapSync s;
    s.on_host(k_door, part("Wall"));
    // This player changed it and told the host, which takes it.
    s.on_host(k_door, part("Window"));
    CHECK(s.due({at(k_door, 2, part("Window"), true)}, {}).empty());
}

TEST(wall_swap_args_round_trip_and_checks)
{
    const WallSwapArgs args{k_door, part("Window", "/Game/Materials/MI_A.MI_A")};
    const auto back = decode_swap(encode_swap(args));
    CHECK(back.has_value());
    CHECK_EQ(back->slot, k_door);
    CHECK(same_part(back->look, args.look));
    CHECK(!decode_swap(encode_swap(WallSwapArgs{"", part("Window")})).has_value());
    WallLook native = part("Window");
    native.part_class = "/Script/GSS2.CustomizationHousePart";
    CHECK(!decode_swap(encode_swap(WallSwapArgs{k_door, native})).has_value());
    WallLook no_mesh = part("Window");
    no_mesh.mesh.clear();
    CHECK(!(WallSwapMsg{k_door, no_mesh}.valid()));
    WallLook bad_material = part("Window", "MI_A");
    CHECK(!(WallSwapMsg{k_door, bad_material}.valid()));
    Bytes extra = encode_swap(args);
    extra.push_back(0);
    CHECK(!decode_swap(extra).has_value());
}

TEST(wall_swap_message_round_trips)
{
    WallLook look = part("Window");
    look.sides.push_back(WallSidePaint{1, WallPaint{12.f, 100.f, 1.f, 1.f, 1.f, 1.f, 2, "/Game/W.W"}});
    const auto decoded = decode(encode(WallSwapMsg{k_pillar, look}));
    CHECK(decoded.has_value());
    const auto* msg = std::get_if<WallSwapMsg>(&*decoded);
    CHECK(msg != nullptr);
    CHECK_EQ(msg->slot, k_pillar);
    CHECK_EQ(msg->look.sides.size(), std::size_t{1});
    CHECK_EQ(msg->look.sides[0].paint.wallpaper, std::string("/Game/W.W"));
    // A side past the back is refused.
    look.sides.push_back(WallSidePaint{2, WallPaint{}});
    CHECK(!decode(encode(WallSwapMsg{k_pillar, look})).has_value());
}
