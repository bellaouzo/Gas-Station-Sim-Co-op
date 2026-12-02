#include "Check.h"

#include "core/Protocol.h"
#include "core/Version.h"

#include <initializer_list>
#include <span>
#include <vector>

using namespace gsscoop::core;

namespace
{

template <class T> const T* decode_as(const Bytes& bytes, std::optional<Message>& holder)
{
    holder = decode(bytes);
    return holder ? std::get_if<T>(&*holder) : nullptr;
}

PlayerTransform sample_transform()
{
    PlayerTransform t;
    t.id = 3;
    t.seq = 0xFFFFFFF0u;
    t.time = 12345.678;
    t.pose.pos = {100.5f, -20.25f, 3.0f};
    t.pose.rot = {-10.0f, 179.5f, 0.25f};
    t.pose.vel = {600.0f, 0.0f, -980.0f};
    return t;
}

bool same_vec(const Vec3& a, const Vec3& b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

bool same_transform(const PlayerTransform& a, const PlayerTransform& b)
{
    return a.id == b.id && a.seq == b.seq && a.time == b.time && same_vec(a.pose.pos, b.pose.pos) &&
           a.pose.rot.pitch == b.pose.rot.pitch && a.pose.rot.yaw == b.pose.rot.yaw &&
           a.pose.rot.roll == b.pose.rot.roll && same_vec(a.pose.vel, b.pose.vel);
}

std::vector<Message> every_message()
{
    return {
        HelloMsg{k_protocol_version, "Joel", "Station_01"},
        WelcomeMsg{2, {PlayerInfo{1, "Host"}, PlayerInfo{3, "Bob"}}},
        WelcomeMsg{2, {}},
        RejectMsg{RejectReason::Full, "session is full"},
        PlayerJoinedMsg{PlayerInfo{4, "Alice"}},
        PlayerLeftMsg{2},
        TransformMsg{sample_transform()},
        ActionRequestMsg{7, 3, 12, Bytes{1, 2, 3}},
        ActionRequestMsg{8, 3, k_no_entity, {}},
        ActionResultMsg{7, ActionStatus::BadArgs, Bytes{9}},
        ActionAppliedMsg{3, 12, 2, Bytes{4, 5}},
        CustomerSpawnMsg{5, 6, "/Game/C.C_C", "/Game/V.V_C", {1, 2, 3}, {0, 90, 0}, {4, 5, 6}, {0, 180, 0},
                         {PaintColor{"Color", 1, 0, 0, 1}}, {PaintScalar{"Dirt", 0.25f}}},
        CustomerSpawnMsg{7, k_no_entity, "/Game/C.C_C", "", {}, {}, {}, {}},
        CustomerGoneMsg{6},
        AiTransformsMsg{9, 12.5, {AiPose{5, {1, 2, 3}, {0, 90, 0}}, AiPose{6, {4, 5, 6}, {0, 180, 0}}}},
        AiTransformsMsg{10, 13.0, {}},
        AiTransformsMsg{11, 13.5, {AiPose{7, {1, 2, 3}, {0, 0, 0}, k_pose_hidden}}},
        CustomerAnimMsg{7, CustomerAnimKind::Action, 3},
        CustomerAnimMsg{7, CustomerAnimKind::Dialog, -1},
        CustomerMontageMsg{7, "CharacterMesh0", "/Game/Anims/Enter.Enter", 1.f, 0.25f},
    };
}

} // namespace

TEST(protocol_hello_round_trip)
{
    std::optional<Message> m;
    const auto* hello = decode_as<HelloMsg>(encode(HelloMsg{k_protocol_version, "Joel", "Station_01"}), m);
    CHECK(hello != nullptr);
    if (hello)
    {
        CHECK_EQ(hello->protocol_version, k_protocol_version);
        CHECK_EQ(hello->name, std::string("Joel"));
        CHECK_EQ(hello->map, std::string("Station_01"));
    }
}

TEST(protocol_welcome_round_trip)
{
    std::optional<Message> m;
    const auto* w = decode_as<WelcomeMsg>(encode(WelcomeMsg{2, {PlayerInfo{1, "Host"}, PlayerInfo{3, "Bob"}}}), m);
    CHECK(w != nullptr);
    if (w)
    {
        CHECK_EQ(w->your_id, 2);
        CHECK_EQ(w->players.size(), std::size_t{2});
        if (w->players.size() == 2)
        {
            CHECK_EQ(w->players[0].id, 1);
            CHECK_EQ(w->players[0].name, std::string("Host"));
            CHECK_EQ(w->players[1].id, 3);
            CHECK_EQ(w->players[1].name, std::string("Bob"));
        }
    }
}

TEST(protocol_reject_round_trip)
{
    std::optional<Message> m;
    const auto* r = decode_as<RejectMsg>(encode(RejectMsg{RejectReason::MapMismatch, "wrong map"}), m);
    CHECK(r != nullptr);
    if (r)
    {
        CHECK_EQ(r->reason, RejectReason::MapMismatch);
        CHECK_EQ(r->message, std::string("wrong map"));
    }
}

TEST(protocol_joined_and_left_round_trip)
{
    std::optional<Message> m;
    const auto* j = decode_as<PlayerJoinedMsg>(encode(PlayerJoinedMsg{PlayerInfo{4, "Alice"}}), m);
    CHECK(j != nullptr);
    if (j)
    {
        CHECK_EQ(j->player.id, 4);
        CHECK_EQ(j->player.name, std::string("Alice"));
    }
    std::optional<Message> m2;
    const auto* l = decode_as<PlayerLeftMsg>(encode(PlayerLeftMsg{2}), m2);
    CHECK(l != nullptr);
    if (l)
    {
        CHECK_EQ(l->id, 2);
    }
}

TEST(protocol_transform_round_trip)
{
    const PlayerTransform t = sample_transform();
    const Bytes bytes = encode(TransformMsg{t});
    CHECK_EQ(bytes.size(), std::size_t{1 + 1 + 4 + 8 + 36});  // protocol.md layout
    CHECK_EQ(bytes[0], static_cast<std::uint8_t>(MsgType::PlayerTransform));
    std::optional<Message> m;
    const auto* back = decode_as<TransformMsg>(bytes, m);
    CHECK(back != nullptr);
    if (back)
    {
        CHECK(same_transform(back->transform, t));
    }
}

TEST(protocol_every_message_reencodes_identically)
{
    for (const auto& msg : every_message())
    {
        const Bytes bytes = encode(msg);
        const auto back = decode(bytes);
        CHECK(back.has_value());
        if (back)
        {
            CHECK_EQ(back->index(), msg.index());
            CHECK_EQ(encode(*back), bytes);
        }
    }
}

TEST(protocol_truncated_buffers_rejected)
{
    for (const auto& msg : every_message())
    {
        const Bytes bytes = encode(msg);
        for (std::size_t len = 0; len < bytes.size(); ++len)
        {
            CHECK(!decode(std::span<const std::uint8_t>(bytes.data(), len)).has_value());
        }
    }
}

TEST(protocol_trailing_bytes_rejected)
{
    for (const auto& msg : every_message())
    {
        Bytes bytes = encode(msg);
        bytes.push_back(0);
        CHECK(!decode(bytes).has_value());
    }
}

TEST(protocol_unknown_types_rejected)
{
    for (const std::uint8_t type : std::initializer_list<std::uint8_t>{0, 6, 9, 11, 99, 255})
    {
        CHECK(!decode(Bytes{type, 0, 0, 0}).has_value());
        CHECK(!decode(Bytes{type}).has_value());
    }
}
