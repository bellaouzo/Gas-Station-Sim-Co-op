#include "Check.h"
#include "common/Ini.h"
#include "core/protocol/Protocol.h"
#include "core/sync/Markers.h"
#include "platform/Config.h"
#include "platform/KeyBinds.h"

#include <filesystem>
#include <string>
#include <vector>

using namespace gsscoop::core;
using gsscoop::platform::KeyAction;
using gsscoop::platform::KeyBinds;

namespace
{

constexpr int k_middle_mouse = 0x04;

MarkerTarget target(std::vector<std::string> classes)
{
    return marker_target(classes);
}

bool is(const MarkerTarget& t, MarkerKind kind, const std::string& detail = {})
{
    return t.kind == kind && t.detail == detail;
}

} // namespace

TEST(marker_target_names_the_game_classes)
{
    CHECK(is(target({"Food_3_C", "FoodBase", "GasStationProduct", "Product", "Item", "Actor", "Object"}),
             MarkerKind::Product, "Food"));
    CHECK(
        is(target({"SoftDrink_2_C", "SoftDrink", "GasStationProduct", "Product"}), MarkerKind::Product, "Soft drink"));
    CHECK(is(target({"Drugs_1_C", "Consumables", "GasStationProduct", "Product"}), MarkerKind::Product));
    CHECK(is(target({"TrashItem_PrologueTrash_C", "00_TrashItem_C", "TrashItemBase", "Product", "Item"}),
             MarkerKind::Trash));
    CHECK(
        is(target({"TrashBinSmall_BP_C", "TrashBin_Base_BP_C", "TrashBin", "InteractableBuilding"}), MarkerKind::Bin));
    CHECK(is(target({"Container_BP_C", "TrashBin_Base_BP_C", "TrashBin"}), MarkerKind::Bin));
    CHECK(is(target({"FuelStation_Bp_C", "FuelStation", "InteractableBuilding"}), MarkerKind::Pump));
    CHECK(is(target({"FuelPistol_C", "FuelPistolBase", "Actor"}), MarkerKind::Pump));
    CHECK(is(target({"CashShop_BP_C", "CashShop", "InteractableBuilding"}), MarkerKind::Register));
    CHECK(is(target({"CarWashStation_BP_C", "CarWashStation"}), MarkerKind::CarWash));
    CHECK(is(target({"AmericanCar_BP_C", "00_Vehicle_C", "GSSWheeledVehicle", "WheeledVehicle", "Pawn"}),
             MarkerKind::Car));
    CHECK(is(target({"AmericanCar_Door_L_BP_C", "CarDoor_Base_BP_C", "CarDoor", "VehiclePart", "Product"}),
             MarkerKind::CarPart));
    CHECK(is(target({"Customer_NBM_FE_09_C", "AIHuman_NBM_Female_BP_C", "AIHumanBase_BP_C", "AICharacterBase",
                     "GSSCharacterBase", "Character"}),
             MarkerKind::Customer));
    CHECK(is(target({"Employee_Base_C", "AIHumanBase_BP_C", "AICharacterBase"}), MarkerKind::Worker));
    CHECK(is(target({"SupBox_BP_C", "SupBox", "ItemBox", "Item"}), MarkerKind::Box));
    CHECK(is(target({"StaticMeshActor", "Actor", "Object"}), MarkerKind::Spot));
    CHECK(is(target({}), MarkerKind::Spot));
}

TEST(marker_target_reads_the_shelf_goods)
{
    const auto shelf = [](std::string own) { return target({own, "00_Stand_C", "Shelf", "InteractableBuilding"}); };
    CHECK(is(shelf("BigStandSoftDrinks_lvl1_C"), MarkerKind::Shelf, "Soft drinks"));
    CHECK(is(shelf("SmallStandCarCare_lvl_C"), MarkerKind::Shelf, "Car care"));
    CHECK(is(shelf("MiddleStandDrugs_lvl2_C"), MarkerKind::Shelf, "Drugs"));
    CHECK(is(shelf("BigStandIceCreamlvl_1_C"), MarkerKind::Shelf, "Ice cream"));
    CHECK(is(shelf("StandPastries_lvl1_C"), MarkerKind::Shelf, "Pastries"));
    CHECK(is(shelf("BigStandSoftToys_C"), MarkerKind::Shelf, "Soft toys"));
    CHECK(is(target({"00_Stand_C", "Shelf"}), MarkerKind::Shelf));
    CHECK(is(target({"PartySpotTable", "Shelf"}), MarkerKind::Shelf));
}

TEST(marker_labels)
{
    CHECK_EQ(marker_label(MarkerKind::Spot, ""), std::string());
    CHECK_EQ(marker_label(MarkerKind::Product, "Food"), std::string("Food"));
    CHECK_EQ(marker_label(MarkerKind::Product, ""), std::string("Product"));
    CHECK_EQ(marker_label(MarkerKind::Shelf, "Soft drinks"), std::string("Shelf: Soft drinks"));
    CHECK_EQ(marker_label(MarkerKind::Shelf, ""), std::string("Shelf"));
    CHECK_EQ(marker_label(MarkerKind::Pump, ""), std::string("Pump"));
    CHECK_EQ(marker_label(MarkerKind::Bin, ""), std::string("Trash bin"));
    for (auto k = static_cast<int>(MarkerKind::Product); k <= static_cast<int>(k_last_marker_kind); ++k)
    {
        CHECK(!marker_label(static_cast<MarkerKind>(k), "").empty());
    }
    CHECK_EQ(spaced_words("SoftDrinks"), std::string("Soft drinks"));
    CHECK_EQ(spaced_words("Food"), std::string("Food"));
    CHECK_EQ(spaced_words(""), std::string());
}

TEST(marker_look_end_and_reach)
{
    const Vec3 from{100.f, 200.f, 300.f};
    const Vec3 ahead = look_end(from, Rot3{0.f, 0.f, 0.f}, 1000.f);
    CHECK_NEAR(ahead.x, 1100.f, 0.01);
    CHECK_NEAR(ahead.y, 200.f, 0.01);
    const Vec3 left = look_end(from, Rot3{0.f, 90.f, 0.f}, 1000.f);
    CHECK_NEAR(left.x, 100.f, 0.01);
    CHECK_NEAR(left.y, 1200.f, 0.01);
    const Vec3 down = look_end(from, Rot3{-90.f, 0.f, 0.f}, 1000.f);
    CHECK_NEAR(down.z, -700.f, 0.01);
    CHECK_NEAR(down.x, 100.f, 0.01);
    // control rotations come as 0 to 360; 270 is straight down too
    CHECK_NEAR(look_end(from, Rot3{270.f, 0.f, 0.f}, 1000.f).z, -700.f, 0.01);

    CHECK(marker_in_reach(from, look_end(from, Rot3{10.f, 45.f, 0.f}, k_marker_reach)));
    CHECK(marker_in_reach(from, Vec3{from.x + k_marker_reach + 1000.f, from.y, from.z}));
    CHECK(!marker_in_reach(from, Vec3{from.x + k_marker_reach * 2, from.y, from.z}));
}

TEST(marker_board_keeps_one_per_player)
{
    MarkerBoard board;
    board.place({2, {1.f, 0.f, 0.f}, MarkerKind::Pump, "", 10.0});
    board.place({3, {2.f, 0.f, 0.f}, MarkerKind::Spot, "", 11.0});
    board.place({2, {5.f, 0.f, 0.f}, MarkerKind::Shelf, "Food", 12.0});
    auto shown = board.active(12.0);
    CHECK_EQ(shown.size(), std::size_t{2});
    if (shown.size() == 2)
    {
        CHECK_EQ(shown[0].owner, PlayerId{3}); // oldest first
        CHECK_EQ(shown[1].owner, PlayerId{2});
        CHECK(shown[1].kind == MarkerKind::Shelf && shown[1].pos.x == 5.f);
    }
    CHECK(board.has(2, 12.0));
    CHECK(board.clear(2));
    CHECK(!board.clear(2));
    CHECK(!board.has(2, 12.0));
}

TEST(marker_board_expires_and_fades)
{
    MarkerBoard board;
    const Marker m{1, {}, MarkerKind::Spot, "", 100.0};
    board.place(m);
    CHECK_NEAR(MarkerBoard::alpha(m, 100.0), 1.0, 1e-6);
    CHECK_NEAR(MarkerBoard::alpha(m, 100.0 + MarkerBoard::k_lifetime - MarkerBoard::k_fade), 1.0, 1e-6);
    CHECK_NEAR(MarkerBoard::alpha(m, 100.0 + MarkerBoard::k_lifetime - MarkerBoard::k_fade / 2), 0.5, 1e-4);
    CHECK_NEAR(MarkerBoard::alpha(m, 100.0 + MarkerBoard::k_lifetime + 5), 0.0, 1e-6);
    CHECK_EQ(board.active(100.0 + MarkerBoard::k_lifetime - 0.01).size(), std::size_t{1});
    CHECK(board.active(100.0 + MarkerBoard::k_lifetime).empty());
    CHECK(!board.has(1, 100.0 + MarkerBoard::k_lifetime));
    board.expire(100.0 + MarkerBoard::k_lifetime - 1.0);
    CHECK_EQ(board.size(), std::size_t{1});
    board.expire(100.0 + MarkerBoard::k_lifetime);
    CHECK_EQ(board.size(), std::size_t{0});
}

TEST(marker_gate_is_per_player)
{
    MarkerGate gate{MarkerGate::k_host_gap};
    CHECK(gate.allow(2, 10.0));
    CHECK(!gate.allow(2, 10.0 + MarkerGate::k_host_gap / 2));
    CHECK(gate.allow(3, 10.0 + MarkerGate::k_host_gap / 2));
    CHECK(gate.allow(2, 10.0 + MarkerGate::k_host_gap + 0.01));
    gate.forget(3);
    CHECK(gate.allow(3, 10.0 + MarkerGate::k_host_gap / 2 + 0.01));
    CHECK(MarkerGate::k_host_gap < MarkerGate::k_send_gap);
}

TEST(marker_messages_round_trip_and_check)
{
    const PlayerMarkerMsg sent{3, Vec3{-1200.f, 340.5f, 98.f}, MarkerKind::Shelf, "Soft drinks"};
    CHECK(sent.valid());
    const auto back = decode(encode(sent));
    const auto* got = back ? std::get_if<PlayerMarkerMsg>(&*back) : nullptr;
    CHECK(got != nullptr);
    if (got)
    {
        CHECK_EQ(got->sender, PlayerId{3});
        CHECK(got->kind == MarkerKind::Shelf);
        CHECK_EQ(got->detail, std::string("Soft drinks"));
        CHECK_NEAR(got->pos.y, 340.5f, 1e-6);
    }
    PlayerMarkerMsg bad = sent;
    bad.pos.x = k_max_coord * 2;
    CHECK(!bad.valid());
    bad = sent;
    bad.detail = std::string(k_max_marker_detail + 1, 'a');
    CHECK(!bad.valid());
    bad = sent;
    bad.detail = "Soft\ndrinks";
    CHECK(!bad.valid());
    bad = sent;
    bad.kind = static_cast<MarkerKind>(static_cast<int>(k_last_marker_kind) + 1);
    CHECK(!bad.valid());
    CHECK(!decode(encode(bad)).has_value());

    const auto clear = decode(encode(MarkerClearMsg{2}));
    const auto* cleared = clear ? std::get_if<MarkerClearMsg>(&*clear) : nullptr;
    CHECK(cleared != nullptr && cleared->sender == 2);
}

TEST(marker_key_defaults_to_the_middle_mouse_button)
{
    const KeyBinds binds = KeyBinds::defaults();
    CHECK_EQ(gsscoop::platform::key_name(binds[KeyAction::Mark]), std::string("MiddleMouse"));
    CHECK(gsscoop::platform::key_clash(binds, KeyAction::Mark).empty());

    bool middle = false;
    const auto held = [&](int key) { return middle && key == k_middle_mouse; };
    gsscoop::platform::KeyPoller poller;
    poller.sync(held);
    middle = true;
    const auto pressed = poller.poll(binds, held);
    CHECK(pressed.size() == 1 && pressed[0] == KeyAction::Mark);

    const auto dir = std::filesystem::temp_directory_path() / "gsscoop-tests" / "marker-key";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto path = dir / "GSSCoop.ini";
    const auto config = gsscoop::platform::load_or_create_config(path);
    CHECK(config.keys[KeyAction::Mark] == binds[KeyAction::Mark]);
    CHECK_EQ(gsscoop::platform::ini_string(path, L"Keys", L"Mark", ""), std::string("MiddleMouse"));
}
