#pragma once
// Samples of the messages for session, players and what every system shares.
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

inline std::vector<core::Message> session_samples()
{
    using namespace core;
    const Vec3 pos{-1500.5f, 20.25f, 98.f};
    const Rot3 rot{-5.f, 271.5f, 0.125f};
    return {
        HelloMsg{k_protocol_version, "Joel", "Station_01"},
        HelloMsg{k_protocol_version, "Joel", "Station_01", GameIdentity{"0.1.0", 1234567, {10, 20, 4000000000u}}},
        HelloMsg{k_protocol_version, "Joel", "Menu_Map4", GameIdentity{"0.1.0", 1, {}}, HelloPurpose::World},
        HelloMsg{k_protocol_version, "Joel", "Station_01", GameIdentity{"0.1.0", 1, {}}, HelloPurpose::Play, "Pumps42"},
        HelloMsg{k_protocol_version, "Joel", "Station_01", GameIdentity{"0.1.0", 1, {}}, HelloPurpose::Play, {}, 99},
        HelloMsg{k_protocol_version,
                 "Joel",
                 "Station_01",
                 GameIdentity{"0.1.0", 1, {}},
                 HelloPurpose::Play,
                 {},
                 99,
                 0x8123456789abcdefull},
        WelcomeMsg{2, {PlayerInfo{1, "Host"}, PlayerInfo{3, "Bob"}}},
        PlayerRestoreMsg{},
        PlayerRestoreMsg{true,
                         true,
                         pos,
                         rot,
                         "/Game/Items/JerryCan_BP.JerryCan_BP_C",
                         {"/Game/Items/JerryCan_BP.JerryCan_BP_C", "/Game/Items/Broom_BP.Broom_BP_C"},
                         {7, 4000000000u}},
        WelcomeMsg{2, {PlayerInfo{1, "Host"}}, GameIdentity{"0.1.0", 7, {5}}},
        WelcomeMsg{2, {}},
        WelcomeMsg{3, {PlayerInfo{1, "Host"}}, GameIdentity{"0.1.0", 7, {}}, 0x8000000000000001ull},
        RejectMsg{RejectReason::Full, "session is full"},
        RejectMsg{RejectReason::NoWorld, "no save"},
        PlayerJoinedMsg{PlayerInfo{4, "Alice"}},
        PlayerLeftMsg{2},
        GoodbyeMsg{LeaveReason::Quit},
        TransformMsg{sample_transform()},
        EntityBindMsg{0x01020304u, EntityKind::Placed, "/Game/Props/Pump.Pump_C", pos},
        EntityBindMsg{9, EntityKind::Path, "Station_01:PersistentLevel.Register_2", {}},
        EntityGoneMsg{0xFFFFFFFEu},
        EntitiesSyncedMsg{412},
        EntitiesSyncedMsg{0},
        ActionRequestMsg{7, 3, 12, Bytes{1, 2, 3}},
        ActionRequestMsg{8, 3, k_no_entity, {}},
        ActionResultMsg{7, ActionStatus::BadArgs, Bytes{9}},
        ActionAppliedMsg{3, 12, 2, Bytes{4, 5}},
        WorldBeginMsg{1300000, 0xCAFEF00Du, "AutoSave12_DM.sav", "DemoMapka"},
        WorldChunkMsg{60000, Bytes{1, 2, 3}},
        WorldAckMsg{120000},
        WorldWaitMsg{WorldWaitReason::Intro, 42, "DemoMapka"},
        WorldWaitMsg{WorldWaitReason::NewGame, 0, ""},
        FieldValuesMsg{3, 55, {TextValue{0, Bytes{'1', '2'}}, TextValue{4, Bytes{'T', 'r', 'u', 'e'}}}},
        FieldValuesMsg{1, k_no_entity, {}},
        ForwardedCallMsg{2, 56, {TextValue{1, Bytes{'(', 'X', '=', '1', ')'}}}},
        PlayerGestureMsg{},
        PlayerGestureMsg{4, Gesture::Use},
        PlayerMarkerMsg{},
        PlayerMarkerMsg{3, pos, MarkerKind::Shelf, "Soft drinks"},
        MarkerClearMsg{2},
        StyleChoiceMsg{5, 2},
        StyleChoiceMsg{},
        PlayerStylesMsg{{PlayerStyle{1, 1, 0}, PlayerStyle{2, 6, 4}, PlayerStyle{4, 1, 1}}},
        PlayerStylesMsg{},
        ChatSayMsg{"anyone seen the tanker?"},
        ChatSayMsg{std::string(k_max_chat_bytes, 'a')},
        ChatLineMsg{2, "restocking the chips, \xc3\xa9 ok"},
        ChatLineMsg{1, "x"},
        ChatRefusedMsg{ChatRefusal::TooFast},
        ChatRefusedMsg{ChatRefusal::Empty},
        StateDigestMsg{StateDigest{digest_part::k_all, 1234.56f, 14500, 42, 0xdeadbeef, 0x12345678, 0x9abcdef0, 812.5f,
                                   17, 0x55aa}},
        StateDigestMsg{},
        ResyncRequestMsg{digest_part::k_shelves | digest_part::k_money},
        ResyncRequestMsg{digest_part::k_levels},
        LevelSetMsg{{LevelShown{"GasStation_lvl2", true}, LevelShown{"Roof_GableWood_Level_2", false}}},
        LevelSetMsg{},
    };
}

} // namespace gsscoop::test
