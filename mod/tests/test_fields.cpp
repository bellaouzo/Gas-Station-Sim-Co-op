#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Fields.h"
#include "core/protocol/Protocol.h"

#include <cstddef>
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

} // namespace

TEST(fields_every_message_round_trips)
{
    check_every_message(std::make_index_sequence<std::variant_size_v<MessageVariant>>{});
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
