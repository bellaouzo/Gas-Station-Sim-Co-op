#pragma once
// At least one valid sample of every message, with no field left at its default where the checks allow it.
#include "core/protocol/Protocol.h"
#include "core/Version.h"

#include <vector>

namespace gsscoop::test
{

inline core::PlayerTransform sample_transform()
{
    core::PlayerTransform t;
    t.id = 3;
    t.seq = 0xFFFFFFF0u;
    t.time = 12345.678;
    t.pose.pos = {100.5f, -20.25f, 3.0f};
    t.pose.rot = {-10.0f, 179.5f, 0.25f};
    t.pose.vel = {600.0f, 0.0f, -980.0f};
    return t;
}

inline std::vector<core::Message> every_message()
{
    using namespace core;
    const Vec3 pos{-1500.5f, 20.25f, 98.f};
    const Rot3 rot{-5.f, 271.5f, 0.125f};
    const Vec3 origin{7.f, -8.5f, 9.25f};
    return {
        HelloMsg{k_protocol_version, "Joel", "Station_01"},
        HelloMsg{k_protocol_version, "Joel", "Station_01", GameIdentity{"0.1.0", 1234567, {10, 20, 4000000000u}}},
        HelloMsg{k_protocol_version, "Joel", "Menu_Map4", GameIdentity{"0.1.0", 1, {}}, HelloPurpose::World},
        HelloMsg{k_protocol_version, "Joel", "Station_01", GameIdentity{"0.1.0", 1, {}}, HelloPurpose::Play, "Pumps42"},
        WelcomeMsg{2, {PlayerInfo{1, "Host"}, PlayerInfo{3, "Bob"}}},
        WelcomeMsg{2, {PlayerInfo{1, "Host"}}, GameIdentity{"0.1.0", 7, {5}}},
        WelcomeMsg{2, {}},
        RejectMsg{RejectReason::Full, "session is full"},
        RejectMsg{RejectReason::NoWorld, "no save"},
        PlayerJoinedMsg{PlayerInfo{4, "Alice"}},
        PlayerLeftMsg{2},
        GoodbyeMsg{LeaveReason::Quit},
        TransformMsg{sample_transform()},
        EntityBindMsg{0x01020304u, EntityKind::Placed, "/Game/Props/Pump.Pump_C", pos},
        EntityBindMsg{9, EntityKind::Path, "Station_01:PersistentLevel.Register_2", {}},
        EntityGoneMsg{0xFFFFFFFEu},
        MoneyStateMsg{-1234.75f},
        MoneyDeltaMsg{0.5f},
        TimeSyncMsg{412, 23, 59, 0.875f, 21.5f, 1300.25f},
        ShelfContentsMsg{17, {ShelfItem{"/Game/Items/Food_1.Food_1_C", 6}, ShelfItem{"/Game/Items/Oil.Oil_C", 0}}},
        ShelfContentsMsg{18, {}},
        ShelfStockMsg{17, "/Game/Items/Food_1.Food_1_C", 12},
        ShelfDeltaMsg{17, "/Game/Items/Food_1.Food_1_C", -k_max_stock_delta},
        LockClaimMsg{40},
        LockReleaseMsg{41},
        LockStateMsg{42, 3},
        NozzlePoseMsg{2, 4, 9, 3.25, true, {1, 2, 3}, {0, 90, 0}},
        NozzlePoseMsg{1, 4, 10, 3.5, false, {}, {}},
        WarehouseContentsMsg{{ShelfItem{"/Game/Items/Soda.Soda_C", 48}}},
        WarehouseContentsMsg{{}},
        WarehouseStockMsg{"/Game/Items/Soda.Soda_C", 47},
        WarehouseDeltaMsg{"/Game/Items/Soda.Soda_C", 24},
        ActionRequestMsg{7, 3, 12, Bytes{1, 2, 3}},
        ActionRequestMsg{8, 3, k_no_entity, {}},
        ActionResultMsg{7, ActionStatus::BadArgs, Bytes{9}},
        ActionAppliedMsg{3, 12, 2, Bytes{4, 5}},
        CustomerSpawnMsg{5,
                         6,
                         "/Game/C.C_C",
                         "/Game/V.V_C",
                         {1, 2, 3},
                         {0, 90, 0},
                         {4, 5, 6},
                         {0, 180, 0},
                         {PaintColor{"Color", 1, 0.5f, 0.25f, 0.75f}},
                         {PaintScalar{"Dirt", 0.25f}},
                         2},
        CustomerSpawnMsg{7, k_no_entity, "/Game/C.C_C", "", {}, {}, {}, {}},
        CustomerGoneMsg{6},
        AiTransformsMsg{9, 12.5, {AiPose{5, {1, 2, 3}, {0, 90, 0}}, AiPose{6, {4, 5, 6}, {0, 180, 0}}}},
        AiTransformsMsg{10, 13.0, {}},
        AiTransformsMsg{11, 13.5, {AiPose{7, {1, 2, 3}, {0, 0, 0}, k_pose_hidden | k_pose_movement_mask}}},
        CustomerAnimMsg{7, CustomerAnimKind::Action, 3},
        CustomerAnimMsg{7, CustomerAnimKind::Dialog, -1},
        CustomerMontageMsg{7, "CharacterMesh0", "/Game/Anims/Enter.Enter", 1.5f, 0.25f},
        CustomerTaskMsg{7, "GoToCash_C", 40, 3, 2, 45.5f},
        CustomerTaskMsg{8, "Wander_C", k_no_entity, k_no_player, 0, 0.f},
        CheckoutBasketMsg{40, 7, {BasketItem{"/Game/Items/Soda.Soda_C", 2}, BasketItem{"/Game/Items/Oil.Oil_C", 1}}},
        CheckoutResultMsg{40, 7, 1, 23.75f, 8.5f},
        WorldBeginMsg{1300000, 0xCAFEF00Du, "AutoSave12_DM.sav", "DemoMapka"},
        WorldChunkMsg{60000, Bytes{1, 2, 3}},
        WorldAckMsg{120000},
        FieldValuesMsg{3, 55, {TextValue{0, Bytes{'1', '2'}}, TextValue{4, Bytes{'T', 'r', 'u', 'e'}}}},
        FieldValuesMsg{1, k_no_entity, {}},
        ForwardedCallMsg{2, 56, {TextValue{1, Bytes{'(', 'X', '=', '1', ')'}}}},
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
        TankLevelMsg{1, 160.25f, 200.f},
        TankDeltaMsg{1, -12.5f},
        FuelOrderMsg{0, 100.f},
        DeliveryTruckMsg{77,
                         k_truck_parked | k_truck_door_left,
                         {ShelfItem{"/Game/Items/Soda.Soda_C", 24}, ShelfItem{"/Game/Items/Chips.Chips_C", 12}}},
        DeliveryTruckMsg{78, k_truck_gone, {}},
        TruckDoorMsg{77, 1, true},
        TruckDoorMsg{77, 0, false},
        PalletDoneMsg{77, true},
        PalletDoneMsg{78, false},
        DeliveryOrderMsg{{ShelfItem{"/Game/Items/Soda.Soda_C", 6}}},
        PalletCarryMsg{2, true, "/Game/Meshes/Pallet.Pallet", {90.f, 0.f, -20.f}, 5.f},
        PalletCarryMsg{3, false, "", {}, 0.f},
        ToolCarryMsg{2,
                     "/Game/Blueprints/KeyItems/BigTrashBag_BP.BigTrashBag_BP_C",
                     {ToolPart{"/Game/Meshes/TrashBag.TrashBag", true, {40.f, 15.f, 30.f}, rot, {1.f, 1.f, 1.25f}},
                      ToolPart{"/Game/Meshes/Handle.Handle", false, {42.f, 15.f, 35.f}, {}, {0.5f, 0.5f, 0.5f}}}},
        ToolCarryMsg{3, "", {}},
        DeliveryComingMsg{k_coming_products | k_coming_fuel},
        DeliveryComingMsg{0},
        TankerHoseMsg{90, k_hose_out | k_hose_pouring,
                      "/Game/Blueprints/Buildings/FuelStation/FuelMagazine.FuelMagazine_C", pos,
                      "/Game/Sounds/Pour.Pour", origin},
        TankerHoseMsg{91, k_hose_gone, "", {}, "", {}},
        WorldTogglesMsg{{ToggleState{0, {120.f, -4500.5f, 30.f}, 1}, ToggleState{5, {-300.f, 20.f, 0.f}, 2}}},
        QuestStateMsg{
            {QuestLine{"/Game/Quests/MainQuestLine/MainQuestLine.MainQuestLine",
                       "/Game/Quests/MainQuestLine/Quest_46_BuyGarage/MainGame_Q_46_BuyGarage.MainGame_Q_46_BuyGarage",
                       "/Game/Quests/MainQuestLine/Quest_46_BuyGarage/"
                       "MainGame_Q_46_O_01_BuyGarage.MainGame_Q_46_O_01_BuyGarage_C",
                       45, 0, 2, 5, true},
             QuestLine{"/Game/Quests/Side/SideLine.SideLine", "", "", -1, -1, 0, 0, false}}},
        QuestStateMsg{},
        QuestReportMsg{"/Game/Quests/Q_01/Q_01_O_02_Trash.Q_01_O_02_Trash_C", 3, false},
        QuestReportMsg{"/Game/Quests/Q_01/Q_01_O_03_Mail.Q_01_O_03_Mail_C", 0, true},
        LitterSpawnMsg{120,
                       "/Game/Blueprints/Items/TrashItems/Trash_Cup_01.Trash_Cup_01_C",
                       pos,
                       rot,
                       {1.5f, 1.5f, 0.75f},
                       0x02000003u},
        LitterSpawnMsg{121, "/Game/Blueprints/Dirty/Dirty_Feet.Dirty_Feet_C", origin, {}, {1.f, 1.f, 1.f}, 0},
        LitterGoneMsg{120},
        LitterAnnounceMsg{0x02000004u,
                          "/Game/Blueprints/Items/TrashItems/Trash_FinalProduct.Trash_FinalProduct_C",
                          pos,
                          rot,
                          {2.f, 2.f, 2.f}},
        LitterSyncedMsg{412},
        LitterSyncedMsg{0},
        GameEventsMsg{{RunningEvent{"/Game/Events/Event_SandstormSpawn.Event_SandstormSpawn_C",
                                    EventClock{12, 14, 30, 0.6f}, EventClock{12, 16, 5, 0.7f}}}},
        GameEventsMsg{{}},
        RuinStateMsg{{12, 13, 40}},
        RuinStateMsg{{}},
        TrunkLootMsg{14,
                     2,
                     3,
                     1,
                     4,
                     true,
                     false,
                     8.09f,
                     {TrunkItem{"/Game/Blueprints/Items/Food/Chips.Chips_C", 2}},
                     {TrunkItem{"/Game/Blueprints/Collectibles/Cards/Card_07.Card_07_C", 1}}},
        TrunkLootMsg{15, -1, 0, 0, 0, false, true, 0.f, {}, {}},
    };
}

} // namespace gsscoop::test
