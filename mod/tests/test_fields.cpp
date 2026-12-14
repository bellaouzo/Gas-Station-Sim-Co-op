#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Fields.h"
#include "core/protocol/Protocol.h"

#include <cstddef>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

template <std::size_t I> using MessageAt = std::variant_alternative_t<I, MessageVariant>;

// A value for every field that passes the usual checks: nonzero ids, non-empty strings, one list entry.
template <class T> void fill(T& v)
{
    if constexpr (std::is_same_v<T, AiPose>)
    {
        v = {1, {1.f, 2.f, 3.f}, {4.f, 5.f, 6.f}, 1};
    }
    else if constexpr (std::is_same_v<T, ItemPose>)
    {
        v = {1, {1.f, 2.f, 3.f}, {4.f, 5.f, 6.f}};
    }
    else if constexpr (std::is_same_v<T, ToolPartPose>)
    {
        v = {{1.f, 2.f, 3.f}, {4.f, 5.f, 6.f}};
    }
    else if constexpr (HasFields<T>)
    {
        std::apply([&](auto... field) { (fill(v.*field), ...); }, T::k_fields);
    }
    else if constexpr (std::is_enum_v<T> || std::is_arithmetic_v<T>)
    {
        v = static_cast<T>(1);
    }
    else if constexpr (std::is_same_v<T, std::string>)
    {
        v = "x";
    }
    else if constexpr (std::is_same_v<T, Vec3>)
    {
        v = {1.f, 2.f, 3.f};
    }
    else if constexpr (std::is_same_v<T, Rot3>)
    {
        v = {4.f, 5.f, 6.f};
    }
    else
    {
        v.emplace_back();
        fill(v.back());
    }
}

template <class M> void check_field_message()
{
    M m;
    fill(m);
    if constexpr (std::is_same_v<M, CustomerSpawnMsg>)
    {
        m.vehicle = 2; // a customer is never its own car
    }
    if constexpr (std::is_same_v<M, FloorMaterialMsg>)
    {
        m.material = "/Game/D.D";
    }
    if constexpr (std::is_same_v<M, WallSwapMsg>)
    {
        m.slot = "/Game/A.A:B";
        m.look.part_class = "/Game/C.C_C";
        m.look.mesh = m.look.material0 = m.look.material1 = "/Game/D.D";
    }
    const Bytes bytes = encode(m);
    const auto back = decode(bytes);
    CHECK(back.has_value() && std::holds_alternative<M>(*back));
    if (back)
    {
        CHECK_EQ(encode(*back), bytes);
    }
    for (std::size_t len = 0; len < bytes.size(); ++len)
    {
        CHECK(!decode(std::span<const std::uint8_t>(bytes.data(), len)).has_value());
    }
    Bytes trailing = bytes;
    trailing.push_back(0);
    CHECK(!decode(trailing).has_value());
}

template <class M> void check_default_message()
{
    const Bytes bytes = encode(M{});
    CHECK_EQ(bytes.at(0), static_cast<std::uint8_t>(M::k_type));
    if (const auto back = decode(bytes))
    {
        CHECK(std::holds_alternative<M>(*back));
        CHECK_EQ(encode(*back), bytes);
    }
}

template <class M> void check_message()
{
    check_default_message<M>();
    if constexpr (HasFields<M>)
    {
        check_field_message<M>();
    }
}

template <std::size_t... I> void check_every_message(std::index_sequence<I...>)
{
    (check_message<MessageAt<I>>(), ...);
}

Bytes golden(MsgType type, const std::function<void(ByteWriter&)>& body)
{
    ByteWriter w;
    w.u8(static_cast<std::uint8_t>(type));
    body(w);
    return w.take();
}

} // namespace

TEST(fields_every_message_round_trips)
{
    check_every_message(std::make_index_sequence<std::variant_size_v<MessageVariant>>{});
}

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

TEST(fields_valid_checks_reject_bad_values)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    auto rejected = [](const Message& m) { return !decode(encode(m)).has_value(); };
    CHECK(rejected(MoneyStateMsg{nan}));
    CHECK(rejected(MoneyDeltaMsg{std::numeric_limits<float>::infinity()}));
    CHECK(rejected(TimeSyncMsg{1, 24, 0}));
    CHECK(rejected(TimeSyncMsg{1, 0, 60}));
    CHECK(rejected(TimeSyncMsg{1, 0, 0, 0.f, nan}));
    CHECK(!rejected(TimeSyncMsg{1, 23, 59}));
    CHECK(rejected(ShelfContentsMsg{k_no_entity, {}}));
    CHECK(rejected(ShelfContentsMsg{3, {ShelfItem{"", 1}}}));
    CHECK(rejected(ShelfContentsMsg{3, {ShelfItem{"A", 1}, ShelfItem{"B", -1}}}));
    CHECK(!rejected(ShelfContentsMsg{3, {}}));
    CHECK(rejected(ShelfStockMsg{3, "A", -1}));
    CHECK(rejected(ShelfStockMsg{3, "", 1}));
    CHECK(!rejected(ShelfStockMsg{3, "A", 0}));
    CHECK(rejected(ShelfDeltaMsg{3, "A", 0}));
    CHECK(rejected(WarehouseContentsMsg{{ShelfItem{"", 1}}}));
    CHECK(rejected(WarehouseStockMsg{"A", -5}));
    CHECK(rejected(WarehouseDeltaMsg{"A", 0}));
    CHECK(rejected(LockClaimMsg{k_no_entity}));
    CHECK(rejected(LockReleaseMsg{k_no_entity}));
    CHECK(rejected(LockStateMsg{k_no_entity, 1}));
    CHECK(!rejected(LockStateMsg{4, k_no_player}));
    CHECK(rejected(EntityBindMsg{k_no_entity, EntityKind::Path, "/K"}));
    CHECK(rejected(EntityBindMsg{1, static_cast<EntityKind>(3), "/K"}));
    CHECK(rejected(EntityGoneMsg{k_no_entity}));
    CHECK(rejected(ActionRequestMsg{0, 1}));
    CHECK(rejected(ActionRequestMsg{1, 0}));
    CHECK(rejected(ActionResultMsg{1, static_cast<ActionStatus>(4)}));
    CHECK(rejected(ActionResultMsg{1, ActionStatus::TimedOut}));
    CHECK(rejected(ActionAppliedMsg{0}));
}

namespace
{

enum class Shade : std::uint8_t
{
    Light = 1,
};

struct Inner
{
    std::int16_t a{};
    bool on{};

    static constexpr auto k_fields = std::tuple{&Inner::a, &Inner::on};
};

struct Outer
{
    double t{};
    Shade shade{};
    Rot3 rot;
    std::vector<Inner> inner;
    std::vector<std::uint32_t> ids;

    static constexpr auto k_fields = std::tuple{&Outer::t, &Outer::shade, &Outer::rot, &Outer::inner, &Outer::ids};
};

} // namespace

TEST(fields_cover_every_wire_type)
{
    const Outer in{2.5, Shade::Light, {1, 2, 3}, {Inner{-2, true}, Inner{7, false}}, {10, 20}};
    ByteWriter w;
    fields::write_value(w, in);
    const Bytes bytes = w.take();
    CHECK_EQ(bytes.size(), std::size_t{8 + 1 + 12 + 1 + 2 * 3 + 1 + 2 * 4});

    ByteReader r(bytes);
    Outer out;
    CHECK(fields::read_value(r, out) && r.ok() && r.at_end());
    CHECK(out.t == 2.5 && out.shade == Shade::Light && out.rot.yaw == 2.f);
    CHECK(out.inner.size() == 2 && out.inner[0].a == -2 && out.inner[0].on && !out.inner[1].on);
    CHECK_EQ(out.ids, (std::vector<std::uint32_t>{10, 20}));

    Bytes bad = bytes;
    bad[8 + 1 + 12 + 1 + 2] = 2; // the first bool
    ByteReader rb(bad);
    Outer ignored;
    CHECK(!fields::read_value(rb, ignored));
}
