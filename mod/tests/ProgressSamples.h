#pragma once
// Samples of the messages for quests, the story, unlocks and pickups.
#include "core/protocol/Protocol.h"

#include <vector>

namespace gsscoop::test
{

inline std::vector<core::Message> progress_samples()
{
    using namespace core;
    return {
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
        ChallengeStateMsg{3, ChallengeKind::PostGame, {ChallengePart{5, 10, 300.f, 2, 5}}, 120.f},
        ChallengeStateMsg{},
        KeyPickupTakenMsg{
            KeyPickup{"/Game/DriveableCar_basic/Maps/DemoMapka.DemoMapka:PersistentLevel.PickUpItem_JerryCan_2",
                      "/Game/Blueprints/KeyItems/JerryCan_BP.JerryCan_BP_C"}},
        KeyPickupsMsg{{KeyPickup{"/Game/Maps/A.A:PersistentLevel.PickUpItem_Key_2", "/Game/K.K_C"},
                       KeyPickup{"/Game/Maps/A.A:PersistentLevel.PickUpItem_PickLock_3", "/Game/P.P_C"}}},
        KeyPickupsMsg{},
        KeyItemBoughtMsg{"/Game/Blueprints/KeyItems/BigTrashBag_BP.BigTrashBag_BP_C"},
        KeyItemsBoughtMsg{{"/Game/Blueprints/KeyItems/BigTrashBag_BP.BigTrashBag_BP_C",
                           "/Game/DLC001_Customization/Blueprints/Tools/Hammer/Hammer_BP.Hammer_BP_C"}},
        KeyItemsBoughtMsg{},
        CollectiblesTakenMsg{
            {"/Game/Maps/Demo_map_Environment.Demo_map_Environment:PersistentLevel.CollectibleCard_BP_Child007_2",
             "/Game/Maps/Sublevels/SandPiles.SandPiles:PersistentLevel.CollectibleCard_BP_Child014_2"}},
        CollectiblesTakenMsg{},
        MailReadMsg{{"/Game/Blueprints/Events/Mails/Mail_Uncle_01.Mail_Uncle_01_C",
                     "/Game/Blueprints/Events/Mails/Mail_Vacuum.Mail_Vacuum_C"}},
        MailReadMsg{},
        MailOpenedMsg{{"/Game/Blueprints/Events/Mails/Mail_Uncle_02.Mail_Uncle_02_C"}},
        MailListMsg{{MailListEntry{"/Game/Blueprints/Events/Mails/Mail_Uncle_01.Mail_Uncle_01_C",
                                   EventClock{1, 8, 30, 0.35f}, true},
                     MailListEntry{"/Game/Blueprints/Events/Mails/Mail_Vacuum.Mail_Vacuum_C",
                                   EventClock{4, 17, 5, 0.71f}, false}}},
        MailListMsg{},
        UnlockTagsMsg{
            {{"UnlockableGameplayStuff.CarWash", k_stuff_unlocked}},
            {{"UI.UnlockableWidgets.Tabs.Employees", k_ui_unlocked}, {"UI.UnlockableWidgets.Tabs.VIP", k_ui_hidden}}},
        UnlockTagsMsg{},
        StoryCueMsg{StoryCueKind::PhoneCall, 2, true, 3},
        StoryCueMsg{StoryCueKind::PrologueEnd, 0, false, 1},
        StoryCueMsg{StoryCueKind::PrologueEnd, 0, true, 2, {1096.f, 7864.f, -798.f}, 87.2f},
        StoryCueMsg{StoryCueKind::CallClosed, 4, false, 2},
        StoryStateMsg{true, 77},
        StoryStateMsg{},
    };
}

} // namespace gsscoop::test
