#pragma once
// Samples of the messages for building, decorating, items and litter.
#include "core/protocol/Protocol.h"

#include <vector>

namespace gsscoop::test
{

inline core::PlayerDecalLook sample_decal_look()
{
    core::PlayerDecalLook look;
    look.decal_class = "/Game/DLC001_Customization/Shaders/DecalShader_Customization/TextToRenderShader/BP/"
                       "TextDecal_BP.TextDecal_BP_C";
    look.actor = core::DecalTransform{0.f, 0.f, 0.7071f, 0.7071f, {-1200.5f, 340.f, 150.25f}, {1.f, 2.f, 2.f}};
    look.component = core::DecalTransform{0.5f, -0.5f, 0.5f, 0.5f, {0.f, 0.f, 3.f}, {0.25f, 1.f, 1.f}};
    look.sort_order = 4;
    look.text = "Open 24h";
    look.colour1 = core::DecalColour{0.9f, 0.1f, 0.2f, 1.f};
    look.colour2 = core::DecalColour{0.f, 0.5f, 1.f, 0.5f};
    look.colour3 = core::DecalColour{0.25f, 0.25f, 0.25f, 0.f};
    look.wall = {-1210.f, 340.f, 150.f};
    look.loaded = true;
    look.cleaned = true;
    return look;
}

inline std::vector<core::Message> building_samples()
{
    using namespace core;
    const Vec3 pos{-1500.5f, 20.25f, 98.f};
    const Rot3 rot{-5.f, 271.5f, 0.125f};
    const Vec3 origin{7.f, -8.5f, 9.25f};
    return {
        ItemSpawnMsg{80, "/Game/Items/Soda.Soda_C", pos, rot, 3, ItemPhase::Held, 77, true, origin},
        ItemSpawnMsg{81, "/Game/Items/Oil.Oil_C", pos, rot, k_no_player, ItemPhase::Resting, 0, false, {}},
        ItemAnnounceMsg{77, "/Game/Items/Soda.Soda_C", pos, rot, true, origin},
        ItemUpdateMsg{80, ItemPhase::Moving, pos, rot},
        ItemStateMsg{80, 2, ItemPhase::Moving, pos, rot, true},
        ItemTransformsMsg{3, 501, 77.25, {ItemPose{80, pos, rot}, ItemPose{82, origin, {}}}},
        ItemTransformsMsg{2, 502, 78.0, {}},
        ItemGoneMsg{80},
        BuildingLevelMsg{90, 4, true},
        MapUnlockedMsg{"Sector_Carwash", true},
        LevelStateMsg{"Carwash_Lvl", true, true},
        LevelStateMsg{"Garage_Lvl", true, false},
        DecorationsHiddenMsg{{"Decoration_Fountain_lvl1", "Decoration_Picnic_lvl2"}},
        DecorationsHiddenMsg{},
        ToolCarryMsg{2,
                     "/Game/Blueprints/KeyItems/BigTrashBag_BP.BigTrashBag_BP_C",
                     {-10.f, 5.f, 2.5f},
                     {ToolPart{"/Game/Meshes/TrashBag.TrashBag",
                               true,
                               "/Game/Anim/BagAnim.BagAnim_C",
                               {4.f, 1.f, -3.f},
                               rot,
                               {1.f, 1.f, 1.25f}},
                      ToolPart{"/Game/Meshes/Handle.Handle", false, "", {2.f, 0.f, 5.f}, {}, {0.5f, 0.5f, 0.5f}}},
                     true,
                     200,
                     77},
        ToolCarryMsg{3, "", {}, {}},
        ToolPoseMsg{2,
                    0x9E3779B9u,
                    {-10.f, 5.f, 2.5f},
                    {ToolPartPose{{4.f, 1.f, -3.f}, {-5.f, 90.f, 0.5f}}, ToolPartPose{{2.f, 0.f, 5.25f}, {}}},
                    78},
        WorldTogglesMsg{{ToggleState{0, {120.f, -4500.5f, 30.f}, 1}, ToggleState{5, {-300.f, 20.f, 0.f}, 2}}},
        LitterSpawnMsg{120,
                       "/Game/Blueprints/Items/TrashItems/Trash_Cup_01.Trash_Cup_01_C",
                       pos,
                       rot,
                       {1.5f, 1.5f, 0.75f},
                       0x02000003u},
        LitterPushMsg{3, 120, pos, rot, 0xFFFFFFF0u, true},
        LitterPushMsg{0, 121, origin, {}, 1, false},
        LitterSpawnMsg{121, "/Game/Blueprints/Dirty/Dirty_Feet.Dirty_Feet_C", origin, {}, {1.f, 1.f, 1.f}, 0},
        LitterSpawnMsg{122,
                       "/Game/Blueprints/AICharacters/SubDecals/DenisDecal.DenisDecal_C",
                       pos,
                       rot,
                       {1.f, 1.f, 1.f},
                       0,
                       {LitterDecal{3,
                                    0.8f,
                                    0.2f,
                                    0.1f,
                                    1.f,
                                    origin,
                                    rot,
                                    {1.f, 0.5f, 0.5f},
                                    {20.f, 128.f, 128.f},
                                    7,
                                    true,
                                    true,
                                    true,
                                    pos}}},
        LitterGoneMsg{120},
        LitterAnnounceMsg{0x02000004u,
                          "/Game/Blueprints/Items/TrashItems/Trash_FinalProduct.Trash_FinalProduct_C",
                          pos,
                          rot,
                          {2.f, 2.f, 2.f}},
        LitterSyncedMsg{412},
        LitterSyncedMsg{0},
        PlayerDecalSpawnMsg{130, 0x03000002u, sample_decal_look()},
        PlayerDecalSpawnMsg{131, 0,
                            PlayerDecalLook{"/Game/Decals/Free_DecalToPaint_BP_Child.Free_DecalToPaint_BP_Child_C"}},
        PlayerDecalGoneMsg{130},
        PlayerDecalAnnounceMsg{0x03000002u, sample_decal_look()},
        PlayerDecalsSyncedMsg{25},
        PlayerDecalsSyncedMsg{0},
        DecalDesignBoughtMsg{DecalDesign{"DecalRow0042", 3}},
        DecalDesignsMsg{{DecalDesign{"DecalRow0000", 1}, DecalDesign{"DecalRow0512", 30}}},
        DecalDesignsMsg{},
        WallPaintMsg{40, 1, WallPaint{80.5f, 100.f, 0.25f, 0.5f, 0.75f, 1.f, 1, ""}},
        WallPaintMsg{41, 0,
                     WallPaint{12.f, 100.f, 1.f, 1.f, 1.f, 1.f, 2, "/Game/Materials/MI_Wallpaper_03.MI_Wallpaper_03"}},
        WallPaintedMsg{40, 1, WallPaint{100.f, 100.f, 0.9f, 0.1f, 0.2f, 1.f, 0, ""}},
        WallSwapMsg{"/Game/Maps/Sublevels/GasStation_Levels/GasStation_lvl1_Addon.GasStation_lvl1_Addon:"
                    "PersistentLevel.GasStation_door33_5",
                    WallLook{"/Game/Blueprints/Buildings/Houses/CustomizationParts_New/Customization_Window_BP."
                             "Customization_Window_BP_C",
                             "/Game/Meshes/SM_Window_02.SM_Window_02",
                             "/Game/Materials/MI_Wall_01.MI_Wall_01",
                             "",
                             {{0, WallPaint{75000.f, 75000.f, 0.2f, 0.4f, 0.6f, 1.f, 0, ""}},
                              {1, WallPaint{12.f, 100.f, 1.f, 1.f, 1.f, 1.f, 2, "/Game/W.W"}}}}},
        PieceSpawnMsg{41, "/Game/Blueprints/Buildings/Shelf/SmallStandFood_lvl1.SmallStandFood_lvl1_C", pos, rot,
                      0x02000001u, false},
        PieceSpawnMsg{42,
                      "/Game/Blueprints/Buildings/A_Decoration/InDoorElements/Decoration_Clock.Decoration_Clock_C",
                      origin,
                      {},
                      0,
                      true},
        PieceMoveMsg{41, origin, rot},
        PieceGoneMsg{42},
        PiecesSyncedMsg{57},
        PiecesSyncedMsg{0},
        RoofLevelMsg{"Roof_GableWood_Mat14_Level_3"},
        FloorMaterialMsg{1, "/DLC001_Customization/Materials/MI_Floor_Tiles_02.MI_Floor_Tiles_02"},
        QueuePointsMsg{7, {QueuePoint{pos, rot}, QueuePoint{{pos.x + 120.f, pos.y, pos.z}, rot}}},
        RegisterStyleMsg{7, RegisterStyle{2, 0.f, 0.602431f, 0.369977f, 1.f}},
        RegisterStyleMsg{8, RegisterStyle{}},
    };
}

} // namespace gsscoop::test
