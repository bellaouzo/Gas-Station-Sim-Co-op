#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/Gestures.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

constexpr Gesture k_all[] = {Gesture::PickUp, Gesture::PickUpLow, Gesture::PutHigh,  Gesture::PutMid,
                             Gesture::PutLow, Gesture::Throw,     Gesture::EmptyBin, Gesture::BagLitter,
                             Gesture::Use,    Gesture::Scan,      Gesture::Fuel};

const std::string k_old = "/Game/Assets/Characters/CharacterParts/Meshes/BaseBody/NPC_Base_Skeleton.NPC_Base_Skeleton";
const std::string k_male =
    "/Game/Assets/Characters/NewBaseMesh/ma_baseMesh_final_SK_Skeleton.ma_baseMesh_final_SK_Skeleton";

// "/Game/A/Name.Name": the object is named after its package.
bool object_path(std::string_view path)
{
    const auto dot = path.rfind('.');
    const auto slash = path.rfind('/');
    return path.starts_with("/Game/") && dot != std::string_view::npos && slash < dot &&
           path.substr(slash + 1, dot - slash - 1) == path.substr(dot + 1);
}

} // namespace

TEST(gesture_every_one_has_an_animation_per_body)
{
    for (const Gesture g : k_all)
    {
        const auto anims = gesture_anims(g);
        CHECK_EQ(anims.size(), std::size_t{3});
        for (const auto& anim : anims)
        {
            CHECK(object_path(anim.anim));
            CHECK(object_path(anim.montage));
        }
        // The older NPC body first, then the newer male and female ones.
        CHECK(anims[0].anim.starts_with("/Game/Assets/Characters/Animations/NPCs/"));
        CHECK(anims[1].anim.starts_with("/Game/Assets/Characters/NewBaseMesh/Animations/"));
        CHECK(anims[2].anim.starts_with("/Game/Assets/Characters/NewBaseMesh/Female/"));
    }
}

TEST(gesture_heights_pick_their_own_restock)
{
    CHECK(gesture_anims(Gesture::PutHigh)[1].anim.find("_High") != std::string_view::npos);
    CHECK(gesture_anims(Gesture::PutMid)[1].anim.find("_Mid") != std::string_view::npos);
    CHECK(gesture_anims(Gesture::PutLow)[1].anim.find("_Low") != std::string_view::npos);
    CHECK(gesture_anims(Gesture::Scan)[2].anim.find("Scanning_Loop") != std::string_view::npos);
}

TEST(gesture_only_scan_and_fuel_loop)
{
    for (const Gesture g : k_all)
    {
        CHECK_EQ(gesture_loops(g), g == Gesture::Scan || g == Gesture::Fuel);
        CHECK(!gesture_name(g).empty());
        CHECK(gesture_name(g) != gesture_name(static_cast<Gesture>(0)));
    }
}

TEST(gesture_picks_the_animation_made_for_the_body)
{
    BodyAnimPick pick(gesture_anims(Gesture::Throw), k_male);
    pick.checked(k_old);
    pick.checked(k_male);
    CHECK(pick.chosen() == &gesture_anims(Gesture::Throw)[1]);
    CHECK_EQ(short_asset_name(pick.chosen()->anim), std::string_view("Ma_ThrowingTrash_00"));
}

TEST(gesture_pitch_chooses_the_height)
{
    CHECK(pick_up_gesture(-60.f) == Gesture::PickUpLow);
    CHECK(pick_up_gesture(-10.f) == Gesture::PickUp);
    CHECK(pick_up_gesture(30.f) == Gesture::PickUp);
    CHECK(put_down_gesture(-60.f) == Gesture::PutLow);
    CHECK(put_down_gesture(0.f) == Gesture::PutMid);
    CHECK(put_down_gesture(k_high_pitch + 1.f) == Gesture::PutHigh);
    CHECK(put_down_gesture(k_low_pitch) == Gesture::PutMid);
}

TEST(gesture_pitch_from_a_control_rotation_wraps)
{
    CHECK(pick_up_gesture(300.f) == Gesture::PickUpLow);
    CHECK(put_down_gesture(340.f) == Gesture::PutMid);
    CHECK(put_down_gesture(20.f + 360.f) == Gesture::PutHigh);
    CHECK(put_down_gesture(-320.f) == Gesture::PutHigh);
}

TEST(gesture_hands_pick_up_throw_and_put_down)
{
    HandWatch hands;
    CHECK(!hands.step(0, false, 0.f, 0.0).has_value());
    CHECK(hands.step(7, false, -5.f, 1.0) == Gesture::PickUp);
    CHECK(!hands.step(7, true, -5.f, 1.1).has_value());
    // Still there after the release: a throw, once it has stayed k_settle.
    CHECK(!hands.step(0, true, 0.f, 2.0).has_value());
    CHECK(hands.settling());
    CHECK(!hands.step(0, true, 0.f, 2.0 + HandWatch::k_settle / 2).has_value());
    CHECK(hands.step(0, true, 0.f, 2.0 + HandWatch::k_settle) == Gesture::Throw);
    CHECK(!hands.settling());
    CHECK(hands.step(9, true, -50.f, 3.0) == Gesture::PickUpLow);
    // Gone in the same frame: put on a shelf at once.
    CHECK(hands.step(0, false, 20.f, 4.0) == Gesture::PutHigh);
    CHECK(!hands.step(0, false, 20.f, 4.1).has_value());
}

TEST(gesture_hands_put_down_when_the_shelf_takes_it_a_frame_late)
{
    HandWatch hands;
    hands.step(0, false, 0.f, 0.0);
    hands.step(5, false, 0.f, 1.0);
    CHECK(!hands.step(0, true, -40.f, 2.0).has_value());
    // The height is the one looked at on release.
    CHECK(hands.step(0, false, 0.f, 2.05) == Gesture::PutLow);
    CHECK(!hands.settling());
}

TEST(gesture_hands_a_new_pickup_ends_the_wait_as_a_throw)
{
    HandWatch hands;
    hands.step(0, false, 0.f, 0.0);
    hands.step(5, false, 0.f, 1.0);
    hands.step(0, true, 0.f, 2.0);
    CHECK(hands.step(6, true, 0.f, 2.05) == Gesture::Throw);
    CHECK(!hands.step(6, true, 0.f, 2.1).has_value());
}

TEST(gesture_hands_already_full_at_the_start_are_no_pickup)
{
    HandWatch hands;
    CHECK(!hands.step(7, false, 0.f, 0.0).has_value());
    CHECK(hands.step(0, false, 0.f, 1.0) == Gesture::PutMid);
    hands.reset();
    CHECK(!hands.step(3, false, 0.f, 2.0).has_value());
}

TEST(gesture_click_on_doors_and_machines_is_a_use)
{
    CHECK(click_gesture({"Door_BP_C", "InteractableActor", "Item", "Actor"}, Hands::Empty) == Gesture::Use);
    CHECK(click_gesture({"Lever_C", "Actor"}, Hands::Item) == Gesture::Use);
    CHECK(!click_gesture({}, Hands::Empty).has_value());
    CHECK(!click_gesture({"Door_BP_C"}, Hands::Tool).has_value());
}

TEST(gesture_click_leaves_what_shows_another_way)
{
    CHECK(!click_gesture({"SoftDrink_6_C", "GasStationProduct", "Product", "Item"}, Hands::Empty).has_value());
    CHECK(!click_gesture({"BigStandSoftDrinks_lvl1_C", "00_Stand_C", "Item"}, Hands::Item).has_value());
    CHECK(!click_gesture({"CashShop_BP_C", "CashShop"}, Hands::Empty).has_value());
    CHECK(!click_gesture({"FuelStation_Bp_C", "InteractableActor"}, Hands::Empty).has_value());
    CHECK(!click_gesture({"Trash_Cup_01_C", "00_TrashItem_C", "TrashItemBase"}, Hands::Empty).has_value());
    CHECK(!click_gesture({"AIHuman_NBM_Male_BP_C", "AICharacterBase"}, Hands::Empty).has_value());
}

TEST(gesture_click_with_the_bag_tool)
{
    CHECK(click_gesture({"TrashBinSmall_In_C", "TrashBinSmall_BP_C", "TrashBin"}, Hands::TrashBag) ==
          Gesture::EmptyBin);
    CHECK(click_gesture({"Trash_Paper_2_C", "00_TrashItem_C"}, Hands::TrashBag) == Gesture::BagLitter);
    CHECK(!click_gesture({"Container_BP_C", "TrashBin"}, Hands::TrashBag).has_value());
    CHECK(!click_gesture({"Door_BP_C"}, Hands::TrashBag).has_value());
}

TEST(gesture_gate_keeps_them_apart)
{
    GestureGate gate;
    CHECK(gate.allow(10.0));
    CHECK(!gate.allow(10.0 + GestureGate::k_gap / 2));
    CHECK(gate.allow(10.0 + GestureGate::k_gap + 0.01));
    gate.reset();
    CHECK(gate.allow(0.0));
}

TEST(gesture_message_sends_only_events)
{
    const auto valid = [](Gesture g) { return PlayerGestureMsg{2, g}.valid(); };
    CHECK(valid(Gesture::Throw));
    CHECK(!valid(Gesture::Scan));
    CHECK(!valid(Gesture::Fuel));
    CHECK(!valid(static_cast<Gesture>(0)));
    const PlayerGestureMsg sent{3, Gesture::EmptyBin};
    const auto back = decode(encode(sent));
    const auto* got = back ? std::get_if<PlayerGestureMsg>(&*back) : nullptr;
    CHECK(got != nullptr);
    if (got)
    {
        CHECK_EQ(got->sender, PlayerId{3});
        CHECK(got->gesture == Gesture::EmptyBin);
    }
    const PlayerGestureMsg use{3, Gesture::Use};
    Bytes bytes = encode(use);
    bytes.back() = static_cast<std::uint8_t>(Gesture::Fuel);
    CHECK(!decode(bytes).has_value());
}
