#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"

#include <cstdint>
#include <functional>

using namespace gsscoop::core;

namespace
{

Bytes golden(MsgType type, const std::function<void(ByteWriter&)>& body)
{
    ByteWriter w;
    w.u8(static_cast<std::uint8_t>(type));
    body(w);
    return w.take();
}

} // namespace

// The layouts the hand-written codecs used before the field lists; these must never change silently.
TEST(fields_match_the_old_byte_layout)
{
    CHECK_EQ(encode(MoneyStateMsg{12.5f, 2, 6}), golden(MsgType::MoneyState, [](auto& w) {
                 w.f32(12.5f);
                 w.u8(2);
                 w.u32(6);
             }));
    CHECK_EQ(encode(MoneyDeltaMsg{-3.f, 6}), golden(MsgType::MoneyDelta, [](auto& w) {
                 w.f32(-3.f);
                 w.u32(6);
             }));
    CHECK_EQ(encode(TimeSyncMsg{40, 13, 5, 0.5f, 7.f, 8.f}), golden(MsgType::TimeSync, [](auto& w) {
                 w.u32(40);
                 w.u8(13);
                 w.u8(5);
                 w.f32(0.5f);
                 w.f32(7.f);
                 w.f32(8.f);
             }));
    CHECK_EQ(encode(ShelfContentsMsg{9, {ShelfItem{"A", 2}, ShelfItem{"B", 0}}}),
             golden(MsgType::ShelfContents, [](auto& w) {
                 w.u32(9);
                 w.u8(2);
                 w.str("A");
                 w.u32(2);
                 w.str("B");
                 w.u32(0);
             }));
    CHECK_EQ(encode(ShelfStockMsg{9, "A", 4, 3, 11}), golden(MsgType::ShelfStock, [](auto& w) {
                 w.u32(9);
                 w.str("A");
                 w.u32(4);
                 w.u8(3);
                 w.u32(11);
             }));
    CHECK_EQ(encode(ShelfDeltaMsg{9, "A", -2, 11}), golden(MsgType::ShelfDelta, [](auto& w) {
                 w.u32(9);
                 w.str("A");
                 w.u32(static_cast<std::uint32_t>(-2));
                 w.u32(11);
             }));
    CHECK_EQ(encode(WarehouseContentsMsg{{ShelfItem{"C", 3}}}), golden(MsgType::WarehouseContents, [](auto& w) {
                 w.u16(1);
                 w.str("C");
                 w.u32(3);
             }));
    CHECK_EQ(encode(WarehouseStockMsg{"C", 3, 2, 12}), golden(MsgType::WarehouseStock, [](auto& w) {
                 w.str("C");
                 w.u32(3);
                 w.u8(2);
                 w.u32(12);
             }));
    CHECK_EQ(encode(WarehouseDeltaMsg{"C", -1, 12}), golden(MsgType::WarehouseDelta, [](auto& w) {
                 w.str("C");
                 w.u32(static_cast<std::uint32_t>(-1));
                 w.u32(12);
             }));
    CHECK_EQ(encode(LockClaimMsg{5}), golden(MsgType::LockClaim, [](auto& w) { w.u32(5); }));
    CHECK_EQ(encode(LockReleaseMsg{5}), golden(MsgType::LockRelease, [](auto& w) { w.u32(5); }));
    CHECK_EQ(encode(LockStateMsg{5, 2}), golden(MsgType::LockState, [](auto& w) {
                 w.u32(5);
                 w.u8(2);
             }));
}

TEST(fields_match_the_old_session_layout)
{
    CHECK_EQ(encode(RejectMsg{RejectReason::Full, "full"}), golden(MsgType::Reject, [](auto& w) {
                 w.u8(3);
                 w.str("full");
             }));
    CHECK_EQ(encode(PlayerJoinedMsg{PlayerInfo{4, "Ann"}}), golden(MsgType::PlayerJoined, [](auto& w) {
                 w.u8(4);
                 w.str("Ann");
             }));
    CHECK_EQ(encode(PlayerLeftMsg{4}), golden(MsgType::PlayerLeft, [](auto& w) { w.u8(4); }));
    CHECK_EQ(encode(EntityBindMsg{7, EntityKind::Placed, "/K", {1, 2, 3}}), golden(MsgType::EntityBind, [](auto& w) {
                 w.u32(7);
                 w.u8(2);
                 w.str("/K");
                 w.vec3({1, 2, 3});
             }));
    CHECK_EQ(encode(EntityGoneMsg{7}), golden(MsgType::EntityGone, [](auto& w) { w.u32(7); }));
    CHECK_EQ(encode(ActionRequestMsg{3, 2, 7, Bytes{1, 2}}), golden(MsgType::ActionRequest, [](auto& w) {
                 w.u32(3);
                 w.u16(2);
                 w.u32(7);
                 w.blob(Bytes{1, 2});
             }));
    CHECK_EQ(encode(ActionResultMsg{3, ActionStatus::Denied, Bytes{9}}), golden(MsgType::ActionResult, [](auto& w) {
                 w.u32(3);
                 w.u8(1);
                 w.blob(Bytes{9});
             }));
    CHECK_EQ(encode(ActionAppliedMsg{2, 7, 1, Bytes{}}), golden(MsgType::ActionApplied, [](auto& w) {
                 w.u16(2);
                 w.u32(7);
                 w.u8(1);
                 w.blob(Bytes{});
             }));
    CHECK_EQ(encode(WelcomeMsg{2, {PlayerInfo{1, "H"}}}), golden(MsgType::Welcome, [](auto& w) {
                 w.u8(2);
                 w.u8(1);
                 w.u8(1);
                 w.str("H");
                 w.str("");
                 w.u32(0);
                 w.u8(0);
                 w.u64(0);
             }));
}

TEST(fields_match_the_old_transform_and_world_layout)
{
    const PlayerTransform t{3, 9, 1.5, Pose{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}}};
    CHECK_EQ(encode(TransformMsg{t}), golden(MsgType::PlayerTransform, [](auto& w) {
                 w.u8(3);
                 w.u32(9);
                 w.f64(1.5);
                 w.vec3({1, 2, 3});
                 w.rot3({4, 5, 6});
                 w.vec3({7, 8, 9});
             }));
    CHECK_EQ(encode(WorldBeginMsg{10, 0xABCD, "A.sav", "Map"}), golden(MsgType::WorldBegin, [](auto& w) {
                 w.u32(10);
                 w.u32(0xABCD);
                 w.str("A.sav");
                 w.str("Map");
             }));
    CHECK_EQ(encode(WorldChunkMsg{5, Bytes{1, 2, 3}}), golden(MsgType::WorldChunk, [](auto& w) {
                 w.u32(5);
                 w.blob(Bytes{1, 2, 3});
             }));
    CHECK_EQ(encode(WorldAckMsg{7}), golden(MsgType::WorldAck, [](auto& w) { w.u32(7); }));
}

TEST(fields_match_the_old_customer_layout)
{
    CustomerSpawnMsg spawn{3, 4, "C", "V", {1, 2, 3}, {4, 5, 6}, {7, 8, 9}, {10, 11, 12}};
    spawn.paint_colors = {PaintColor{"Color", 0.5f, 0.25f, 0.125f, 1.f}};
    spawn.paint_scalars = {PaintScalar{"S", 2.f}};
    spawn.vehicle_setup = 2;
    CHECK_EQ(encode(spawn), golden(MsgType::CustomerSpawn, [](auto& w) {
                 w.u32(3);
                 w.u32(4);
                 w.str("C");
                 w.str("V");
                 w.vec3({1, 2, 3});
                 w.rot3({4, 5, 6});
                 w.vec3({7, 8, 9});
                 w.rot3({10, 11, 12});
                 w.u8(1);
                 w.str("Color");
                 w.f32(0.5f);
                 w.f32(0.25f);
                 w.f32(0.125f);
                 w.f32(1.f);
                 w.u8(1);
                 w.str("S");
                 w.f32(2.f);
                 w.u8(2);
             }));
    CHECK_EQ(encode(CustomerGoneMsg{4}), golden(MsgType::CustomerGone, [](auto& w) { w.u32(4); }));
    // packed: flags (bit 7 tilted), id, quarter centimetres in 24 bits, yaw, then pitch and roll if tilted
    const AiTransformsMsg ai{42, 2.5, {AiPose{7, {1, 2, -0.25f}, {90, 45, -90}, 3}, AiPose{300, {}, {}, 0}}};
    CHECK_EQ(encode(ai), golden(MsgType::AiTransforms, [](auto& w) {
                 w.u32(42);
                 w.f64(2.5);
                 w.u8(2);
                 for (const std::uint8_t b : Bytes{0x83, 7, 4, 0, 0, 8, 0, 0, 0xFF, 0xFF, 0xFF})
                 {
                     w.u8(b);
                 }
                 w.u16(0x2000);
                 w.u16(0x4000);
                 w.u16(0xC000);
                 for (const std::uint8_t b : Bytes{0, 0xAC, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0})
                 {
                     w.u8(b);
                 }
                 w.u16(0);
             }));
    CHECK_EQ(encode(AiSnapMsg{43, 2.5, {AiPose{300, {}, {}, 0}}}), golden(MsgType::AiSnap, [](auto& w) {
                 w.u32(43);
                 w.f64(2.5);
                 w.u8(1);
                 for (const std::uint8_t b : Bytes{0, 0xAC, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0})
                 {
                     w.u8(b);
                 }
                 w.u16(0);
             }));
    CHECK_EQ(encode(CustomerAnimMsg{9, CustomerAnimKind::Dialog, -4}), golden(MsgType::CustomerAnim, [](auto& w) {
                 w.u32(9);
                 w.u8(2);
                 w.u32(static_cast<std::uint32_t>(-4));
             }));
    CHECK_EQ(encode(CustomerMontageMsg{4, "M", "/A", 1.25f, 0.5f}), golden(MsgType::CustomerMontage, [](auto& w) {
                 w.u32(4);
                 w.str("M");
                 w.str("/A");
                 w.f32(1.25f);
                 w.f32(0.5f);
             }));
    CHECK_EQ(encode(CustomerTaskMsg{51, "GoToCash_C", 7, 2, 1, 13.5f, true}),
             golden(MsgType::CustomerTask, [](auto& w) {
                 w.u32(51);
                 w.str("GoToCash_C");
                 w.u32(7);
                 w.u8(2);
                 w.u8(1);
                 w.f32(13.5f);
                 w.u8(1); // arrived
             }));
    CHECK_EQ(encode(CheckoutBasketMsg{7, 51, {{"A", 3}, {"B", 1}}}), golden(MsgType::CheckoutBasket, [](auto& w) {
                 w.u32(7);
                 w.u32(51);
                 w.u8(2);
                 w.str("A");
                 w.u32(3);
                 w.str("B");
                 w.u32(1);
             }));
    CHECK_EQ(encode(CheckoutResultMsg{7, 51, 2, 12.5f, 4.25f}), golden(MsgType::CheckoutResult, [](auto& w) {
                 w.u32(7);
                 w.u32(51);
                 w.u8(2);
                 w.f32(12.5f);
                 w.f32(4.25f);
             }));
}
