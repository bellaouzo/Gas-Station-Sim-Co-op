#include "Check.h"
#include "core/protocol/PosePacking.h"
#include "core/protocol/Protocol.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <variant>

using namespace gsscoop::core;

namespace
{

AiPose through_wire(const AiPose& pose)
{
    const auto back = decode(encode(AiTransformsMsg{1, 0.0, {pose}}));
    const auto* msg = back ? std::get_if<AiTransformsMsg>(&*back) : nullptr;
    CHECK(msg && msg->poses.size() == 1);
    return msg && msg->poses.size() == 1 ? msg->poses[0] : AiPose{};
}

std::size_t pose_bytes(const AiPose& pose)
{
    return encode(AiTransformsMsg{1, 0.0, {pose}}).size() - encode(AiTransformsMsg{1, 0.0, {}}).size();
}

float angle_error(float a, float b)
{
    return std::fabs(std::remainder(a - b, 360.f));
}

Bytes varint(std::uint32_t v)
{
    ByteWriter w;
    write_varint(w, v);
    return w.take();
}

} // namespace

TEST(pose_packing_coord_is_within_an_eighth_of_a_centimetre)
{
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> any(-k_max_coord, k_max_coord);
    for (int i = 0; i < 20000; ++i)
    {
        const float cm = any(rng);
        CHECK(std::fabs(unpack_coord(pack_coord(cm)) - cm) <= k_packed_pos_step / 2);
    }
    CHECK_EQ(unpack_coord(pack_coord(123.25f)), 123.25f);
    CHECK_EQ(unpack_coord(pack_coord(-0.25f)), -0.25f);
    CHECK_EQ(pack_coord(0.1f), 0);
}

TEST(pose_packing_coord_clamps_at_the_edges)
{
    CHECK_EQ(unpack_coord(pack_coord(k_max_coord)), k_max_coord);
    CHECK_EQ(unpack_coord(pack_coord(-k_max_coord)), -k_max_coord);
    CHECK_EQ(unpack_coord(pack_coord(5e6f)), k_max_coord);
    CHECK_EQ(unpack_coord(pack_coord(-std::numeric_limits<float>::infinity())), -k_max_coord);
    CHECK_EQ(pack_coord(std::numeric_limits<float>::quiet_NaN()), 0);
    // 24 bits hold the whole range
    CHECK(pack_coord(k_max_coord) < (1 << 23));
    CHECK(pack_coord(-k_max_coord) >= -(1 << 23));
}

TEST(pose_packing_angles_wrap_and_stay_within_half_a_step)
{
    CHECK_EQ(unpack_angle(pack_angle(0.f)), 0.f);
    CHECK_EQ(unpack_angle(pack_angle(90.f)), 90.f);
    CHECK_EQ(unpack_angle(pack_angle(-90.f)), -90.f);
    CHECK_EQ(unpack_angle(pack_angle(180.f)), 180.f);
    CHECK_EQ(unpack_angle(pack_angle(-180.f)), 180.f);
    CHECK_EQ(unpack_angle(pack_angle(270.f)), -90.f);
    CHECK_EQ(unpack_angle(pack_angle(360.f)), 0.f);
    CHECK_EQ(unpack_angle(pack_angle(-0.001f)), 0.f);
    CHECK_EQ(unpack_angle(pack_angle(359.999f)), 0.f);
    CHECK_EQ(pack_angle(std::numeric_limits<float>::quiet_NaN()), 0);
    CHECK_EQ(pack_angle(std::numeric_limits<float>::infinity()), 0);

    std::mt19937 rng(11);
    std::uniform_real_distribution<float> any(-720.f, 720.f);
    for (int i = 0; i < 20000; ++i)
    {
        const float deg = any(rng);
        const float back = unpack_angle(pack_angle(deg));
        CHECK(back > -180.f && back <= 180.f);
        CHECK(angle_error(back, deg) <= k_packed_angle_step / 2 + 1e-4f);
    }
}

TEST(pose_packing_every_angle_and_coord_packs_back_to_itself)
{
    for (std::uint32_t u = 0; u <= 0xFFFF; ++u)
    {
        CHECK_EQ(pack_angle(unpack_angle(static_cast<std::uint16_t>(u))), static_cast<std::uint16_t>(u));
    }
    const std::int32_t edge = pack_coord(k_max_coord);
    for (std::int32_t u : {-edge, -edge + 1, -70001, -1, 0, 1, 3, 96588, edge - 1, edge})
    {
        CHECK_EQ(pack_coord(unpack_coord(u)), u);
    }
}

TEST(pose_packing_varint_sizes_and_round_trip)
{
    CHECK_EQ(varint(0).size(), std::size_t{1});
    CHECK_EQ(varint(127).size(), std::size_t{1});
    CHECK_EQ(varint(128).size(), std::size_t{2});
    CHECK_EQ(varint(16383).size(), std::size_t{2});
    CHECK_EQ(varint(16384).size(), std::size_t{3});
    CHECK_EQ(varint(0xFFFFFFFFu).size(), std::size_t{5});
    for (std::uint32_t v : {0u, 1u, 127u, 128u, 300u, 16383u, 16384u, 2097151u, 2097152u, 0x7FFFFFFFu, 0xFFFFFFFFu})
    {
        const Bytes bytes = varint(v);
        ByteReader r(bytes);
        std::uint32_t back = 1;
        CHECK(read_varint(r, back) && r.ok() && r.at_end());
        CHECK_EQ(back, v);
    }
}

TEST(pose_packing_varint_rejects_padding_overflow_and_truncation)
{
    auto reads = [](const Bytes& bytes) {
        ByteReader r(bytes);
        std::uint32_t v = 0;
        return read_varint(r, v) && r.ok();
    };
    CHECK(reads({0x00}));
    CHECK(!reads({0x80, 0x00}));                   // 0 in two bytes
    CHECK(!reads({0x81, 0x80, 0x00}));             // 1 in three
    CHECK(reads({0xFF, 0xFF, 0xFF, 0xFF, 0x0F}));  // the largest
    CHECK(!reads({0xFF, 0xFF, 0xFF, 0xFF, 0x1F})); // past 32 bits
    CHECK(!reads({0x80, 0x80, 0x80, 0x80, 0x80, 0x01}));
    CHECK(!reads({0x80}));
}

TEST(pose_packing_ai_pose_keeps_id_flags_and_pose)
{
    const AiPose walker{300, {1234.5f, -20471.25f, -88.75f}, {0.f, -135.f, 0.f}, k_pose_hidden | k_pose_movement_mask};
    const AiPose back = through_wire(walker);
    CHECK_EQ(back.id, walker.id);
    CHECK_EQ(back.flags, walker.flags);
    CHECK(back.pos.x == 1234.5f && back.pos.y == -20471.25f && back.pos.z == -88.75f);
    CHECK(back.rot.pitch == 0.f && back.rot.yaw == -135.f && back.rot.roll == 0.f);

    const AiPose car{70000, {812.33f, 15020.91f, 12.04f}, {-3.3f, 91.27f, 1.9f}, 0};
    const AiPose seen = through_wire(car);
    CHECK_EQ(seen.id, car.id);
    CHECK(std::fabs(seen.pos.x - car.pos.x) <= 0.125f && std::fabs(seen.pos.y - car.pos.y) <= 0.125f &&
          std::fabs(seen.pos.z - car.pos.z) <= 0.125f);
    CHECK(angle_error(seen.rot.pitch, car.rot.pitch) <= 0.003f && angle_error(seen.rot.yaw, car.rot.yaw) <= 0.003f &&
          angle_error(seen.rot.roll, car.rot.roll) <= 0.003f);
}

TEST(pose_packing_ai_pose_sizes)
{
    // was 29 bytes: u32 id, six floats and the flags
    CHECK_EQ(pose_bytes(AiPose{5, {100.f, 200.f, 0.f}, {0.f, 90.f, 0.f}}), std::size_t{13});
    CHECK_EQ(pose_bytes(AiPose{300, {100.f, 200.f, 0.f}, {0.f, 90.f, 0.f}}), std::size_t{14});
    CHECK_EQ(pose_bytes(AiPose{300, {100.f, 200.f, 0.f}, {2.f, 90.f, 0.f}}), std::size_t{18});
    CHECK_EQ(pose_bytes(AiPose{300, {100.f, 200.f, 0.f}, {0.f, 90.f, -1.f}}), std::size_t{18});
    // a tilt under half a step is no tilt
    CHECK_EQ(pose_bytes(AiPose{300, {100.f, 200.f, 0.f}, {0.002f, 90.f, -0.002f}}), std::size_t{14});
    CHECK_EQ(pose_bytes(AiPose{0xFFFFFFFFu, {1.f, 2.f, 3.f}, {1.f, 2.f, 3.f}, k_pose_flags}), std::size_t{21});
}

TEST(pose_packing_item_pose_keeps_all_three_angles)
{
    const ItemTransformsMsg empty{2, 1, 1.0, {}};
    const ItemTransformsMsg msg{2, 1, 1.0, {ItemPose{300, {812.33f, -15020.91f, 97.5f}, {-47.3f, 170.27f, 91.9f}}}};
    // was 28 bytes: u32 id and six floats
    CHECK_EQ(encode(msg).size() - encode(empty).size(), std::size_t{17});
    const auto back = decode(encode(msg));
    const auto* got = back ? std::get_if<ItemTransformsMsg>(&*back) : nullptr;
    CHECK(got && got->poses.size() == 1);
    if (got && got->poses.size() == 1)
    {
        const ItemPose& seen = got->poses[0];
        const ItemPose& sent = msg.poses[0];
        CHECK_EQ(seen.id, sent.id);
        CHECK(seen.pos.z == 97.5f && std::fabs(seen.pos.x - sent.pos.x) <= 0.125f &&
              std::fabs(seen.pos.y - sent.pos.y) <= 0.125f);
        CHECK(angle_error(seen.rot.pitch, sent.rot.pitch) <= 0.003f &&
              angle_error(seen.rot.yaw, sent.rot.yaw) <= 0.003f && angle_error(seen.rot.roll, sent.rot.roll) <= 0.003f);
        CHECK_EQ(encode(*back), encode(msg));
    }
    CHECK(!decode(encode(ItemTransformsMsg{2, 1, 1.0, {ItemPose{k_no_entity, {}, {}}}})).has_value());
}

TEST(pose_packing_ai_pose_bad_numbers_and_far_places_still_decode)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const AiPose odd = through_wire(AiPose{9, {nan, 9e8f, -inf}, {nan, inf, 810.f}, 0xFF});
    CHECK_EQ(odd.id, NetId{9});
    CHECK_EQ(odd.flags, k_pose_flags);
    CHECK(odd.pos.x == 0.f && odd.pos.y == k_max_coord && odd.pos.z == -k_max_coord);
    CHECK(odd.rot.pitch == 0.f && odd.rot.yaw == 0.f && odd.rot.roll == 90.f);
}

TEST(pose_packing_ai_pose_rejects_bytes_it_would_not_write)
{
    auto decodes = [](std::initializer_list<std::uint8_t> pose) {
        ByteWriter w;
        w.u8(static_cast<std::uint8_t>(MsgType::AiTransforms));
        w.u32(1);
        w.f64(0.0);
        w.u8(1);
        for (const std::uint8_t b : pose)
        {
            w.u8(b);
        }
        return decode(w.take()).has_value();
    };
    CHECK(decodes({0, 5, 4, 0, 0, 8, 0, 0, 12, 0, 0, 0, 0x40}));
    CHECK(!decodes({0, 0, 4, 0, 0, 8, 0, 0, 12, 0, 0, 0, 0x40}));                // id 0
    CHECK(!decodes({0, 0x85, 0, 4, 0, 0, 8, 0, 0, 12, 0, 0, 0, 0x40}));          // padded id
    CHECK(!decodes({0, 5, 4, 0, 0, 8, 0, 0, 12, 0, 0, 0}));                      // cut short
    CHECK(!decodes({0, 5, 4, 0, 0, 8, 0, 0, 12, 0, 0, 0, 0x40, 0}));             // a byte too many
    CHECK(!decodes({0x80, 5, 4, 0, 0, 8, 0, 0, 12, 0, 0, 0, 0x40, 0, 0, 0, 0})); // tilted by nothing
    CHECK(decodes({0x80, 5, 4, 0, 0, 8, 0, 0, 12, 0, 0, 0, 0x40, 1, 0, 0, 0}));
    CHECK(!decodes({0, 5, 0xFF, 0xFF, 0x7F, 8, 0, 0, 12, 0, 0, 0, 0x40})); // past k_max_coord
    CHECK(!decodes({0, 5, 0, 0, 0x80, 8, 0, 0, 12, 0, 0, 0, 0x40}));
}
