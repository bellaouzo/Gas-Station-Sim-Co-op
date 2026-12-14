#include "Check.h"
#include "core/sync/BodyAnimPick.h"
#include "core/sync/ToolHold.h"

#include <string>

using namespace gsscoop::core;

namespace
{

const std::string k_old = "/Game/Assets/Characters/CharacterParts/Meshes/BaseBody/NPC_Base_Skeleton.NPC_Base_Skeleton";
const std::string k_male =
    "/Game/Assets/Characters/NewBaseMesh/ma_baseMesh_final_SK_Skeleton.ma_baseMesh_final_SK_Skeleton";
const std::string k_female =
    "/Game/Assets/Characters/NewBaseMesh/Female/Fe_Base_Invis_SK_Skeleton.Fe_Base_Invis_SK_Skeleton";

constexpr BodyAnim k_anims[] = {
    {"/Game/A/Old_Loop.Old_Loop", "/Game/A/Old_Montage.Old_Montage"},
    {"/Game/B/Ma_Loop.Ma_Loop", "/Game/B/Ma_Montage.Ma_Montage"},
    {"/Game/C/Fe_Loop.Fe_Loop", "/Game/C/Fe_Montage.Fe_Montage"},
};

} // namespace

TEST(body_anim_first_fit_stops_the_search)
{
    BodyAnimPick pick(k_anims, k_old);
    CHECK(pick.next() == &k_anims[0]);
    pick.checked(k_old);
    CHECK(pick.chosen() == &k_anims[0]);
    CHECK(pick.next() == nullptr);
    CHECK(!pick.none_fit());
}

TEST(body_anim_skips_other_skeletons_until_one_fits)
{
    BodyAnimPick pick(k_anims, k_male);
    pick.checked(k_old);
    CHECK(pick.chosen() == nullptr);
    CHECK(pick.next() == &k_anims[1]);
    pick.checked(k_male);
    CHECK(pick.chosen() == &k_anims[1]);
    CHECK(pick.chosen()->montage == "/Game/B/Ma_Montage.Ma_Montage");
}

TEST(body_anim_none_fit_says_which_skeleton_each_is_for)
{
    BodyAnimPick pick(k_anims, "/Game/Other/Odd_Skeleton.Odd_Skeleton");
    pick.checked(k_old);
    pick.checked("");
    CHECK(!pick.none_fit());
    pick.checked(k_female);
    CHECK(pick.none_fit());
    CHECK(pick.chosen() == nullptr);
    CHECK_EQ(pick.why_none(), std::string("Old_Loop is for 'NPC_Base_Skeleton'; Ma_Loop didn't load; Fe_Loop is for "
                                          "'Fe_Base_Invis_SK_Skeleton'"));
    pick.checked(k_old); // nothing left to check
    CHECK(pick.chosen() == nullptr);
}

TEST(body_anim_without_a_skeleton_or_anims_fits_nothing)
{
    BodyAnimPick no_skeleton(k_anims, "");
    CHECK(no_skeleton.next() == nullptr);
    CHECK(no_skeleton.none_fit());
    CHECK_EQ(no_skeleton.why_none(), std::string("the body has no skeleton yet"));
    BodyAnimPick no_anims({}, k_old);
    CHECK(no_anims.none_fit());
    CHECK_EQ(no_anims.why_none(), std::string("the tool has no body animation"));
}

TEST(body_anim_short_names)
{
    CHECK(short_asset_name(k_old) == "NPC_Base_Skeleton");
    CHECK(short_asset_name("/Game/A/Thing") == "Thing");
    CHECK(short_asset_name("Plain") == "Plain");
}

TEST(body_anim_broom_has_one_per_body)
{
    const ToolHold broom = hold_for({"Broom_BP_C"});
    CHECK(broom.body_anims.size() == 3);
    CHECK(short_asset_name(broom.body_anims[0].anim) == "Gss_Employee_Broom_Loop_03");
    CHECK(short_asset_name(broom.body_anims[1].anim) == "Ma_EmployeeSwipingFloor_Loop");
    CHECK(short_asset_name(broom.body_anims[2].anim) == "Fe_EmployeeSwipingFloor_Loop");
    for (const auto& anim : broom.body_anims)
    {
        CHECK(!anim.montage.empty());
    }
    CHECK(hold_for({"Hammer_BP_C"}).body_anims.empty());
}
