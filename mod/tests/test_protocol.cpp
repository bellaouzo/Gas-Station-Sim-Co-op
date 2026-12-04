#include "Check.h"

#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/Version.h"

#include <initializer_list>
#include <limits>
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
        HelloMsg{k_protocol_version, "Joel", "Station_01", GameIdentity{"0.1.0", 1234567, {10, 20, 4000000000u}}},
        WelcomeMsg{2, {PlayerInfo{1, "Host"}, PlayerInfo{3, "Bob"}}},
        WelcomeMsg{2, {PlayerInfo{1, "Host"}}, GameIdentity{"0.1.0", 7, {5}}},
        WelcomeMsg{2, {}},
        RejectMsg{RejectReason::Full, "session is full"},
        PlayerJoinedMsg{PlayerInfo{4, "Alice"}},
        PlayerLeftMsg{2},
        GoodbyeMsg{LeaveReason::Quit},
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
        HelloMsg{k_protocol_version, "Joel", "Menu_Map4", GameIdentity{"0.1.0", 1, {}}, HelloPurpose::World},
        HelloMsg{k_protocol_version, "Joel", "Station_01", GameIdentity{"0.1.0", 1, {}}, HelloPurpose::Play, "Pumps42"},
        RejectMsg{RejectReason::NoWorld, "no save"},
        WorldBeginMsg{1300000, 0xCAFEF00Du, "AutoSave12_DM.sav", "DemoMapka"},
        WorldChunkMsg{60000, Bytes{1, 2, 3}},
        WorldAckMsg{120000},
        NozzlePoseMsg{2, 4, 9, 3.25, true, {1, 2, 3}, {0, 90, 0}},
        NozzlePoseMsg{1, 4, 10, 3.5, false, {}, {}},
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

TEST(protocol_hello_identity_round_trip)
{
    std::optional<Message> m;
    const GameIdentity id{"0.2.0", 987654, {1, 2, 300}};
    const auto* hello = decode_as<HelloMsg>(encode(HelloMsg{k_protocol_version, "Joel", "Station_01", id}), m);
    CHECK(hello != nullptr);
    if (hello)
    {
        CHECK_EQ(hello->identity.mod_version, std::string("0.2.0"));
        CHECK_EQ(hello->identity.game_build, 987654u);
        CHECK_EQ(hello->identity.dlcs, (std::vector<std::uint32_t>{1, 2, 300}));
    }
}

TEST(protocol_welcome_identity_round_trip)
{
    std::optional<Message> m;
    const GameIdentity id{"0.2.0", 42, {9}};
    const auto* w = decode_as<WelcomeMsg>(encode(WelcomeMsg{3, {PlayerInfo{1, "Host"}}, id}), m);
    CHECK(w != nullptr);
    if (w)
    {
        CHECK_EQ(w->your_id, 3);
        CHECK_EQ(w->players.size(), std::size_t{1});
        CHECK_EQ(w->host.mod_version, std::string("0.2.0"));
        CHECK_EQ(w->host.game_build, 42u);
        CHECK_EQ(w->host.dlcs, std::vector<std::uint32_t>{9});
    }
}

namespace
{

Bytes hello_with_dlcs(const std::vector<std::uint32_t>& dlcs, std::size_t count)
{
    ByteWriter w;
    w.u8(static_cast<std::uint8_t>(MsgType::Hello));
    w.u16(k_protocol_version);
    w.str("Joel");
    w.str("Station_01");
    w.str("0.1.0");
    w.u32(1);
    w.u8(static_cast<std::uint8_t>(count));
    for (const auto d : dlcs)
    {
        w.u32(d);
    }
    w.u8(0);  // purpose: play
    w.str("");  // room
    return w.take();
}

} // namespace

TEST(protocol_bad_dlc_lists_rejected)
{
    std::vector<std::uint32_t> many(k_max_dlcs + 1);
    for (std::size_t i = 0; i < many.size(); ++i)
    {
        many[i] = static_cast<std::uint32_t>(i + 1);
    }
    CHECK(!decode(hello_with_dlcs(many, many.size())).has_value());
    many.pop_back();
    CHECK(decode(hello_with_dlcs(many, many.size())).has_value());
    CHECK(!decode(hello_with_dlcs({1, 2, 3}, 4)).has_value());  // count says more than is there
    CHECK(!decode(hello_with_dlcs({1, 2}, 1)).has_value());     // count says less
    CHECK(!decode(hello_with_dlcs({2, 1}, 2)).has_value());     // unsorted
    CHECK(!decode(hello_with_dlcs({2, 2}, 2)).has_value());     // duplicate
}

TEST(protocol_encode_caps_dlc_list)
{
    std::vector<std::uint32_t> many(k_max_dlcs + 10);
    for (std::size_t i = 0; i < many.size(); ++i)
    {
        many[i] = static_cast<std::uint32_t>(i + 1);
    }
    std::optional<Message> m;
    const auto* hello =
        decode_as<HelloMsg>(encode(HelloMsg{k_protocol_version, "J", "M", GameIdentity{"0.1.0", 1, many}}), m);
    CHECK(hello != nullptr && hello->identity.dlcs.size() == k_max_dlcs);
}

TEST(protocol_foreign_version_hello_keeps_only_the_version)
{
    Bytes bytes = encode(HelloMsg{static_cast<std::uint16_t>(k_protocol_version + 3), "Joel", "Station_01"});
    bytes.push_back(0xAB);
    std::optional<Message> m;
    const auto* hello = decode_as<HelloMsg>(bytes, m);
    CHECK(hello != nullptr);
    CHECK(hello != nullptr && hello->protocol_version == k_protocol_version + 3 && hello->name.empty());
    CHECK(!decode(Bytes{static_cast<std::uint8_t>(MsgType::Hello), 18}).has_value());
}

TEST(protocol_dlc_helpers)
{
    using Dlcs = std::vector<std::uint32_t>;
    CHECK_EQ(normalize_dlcs({5, 1, 5, 3}), (Dlcs{1, 3, 5}));
    const DlcDiff diff = diff_dlcs({1, 2, 3}, {2, 4});
    CHECK_EQ(diff.only_host, (Dlcs{1, 3}));
    CHECK_EQ(diff.only_client, (Dlcs{4}));
    CHECK(diff_dlcs({1, 2}, {1, 2}).empty());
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

TEST(protocol_implausible_transforms_rejected)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    auto rejected = [](const PlayerTransform& t) { return !decode(encode(TransformMsg{t})).has_value(); };

    PlayerTransform t = sample_transform();
    t.time = std::numeric_limits<double>::quiet_NaN();
    CHECK(rejected(t));
    t.time = -1.0;
    CHECK(rejected(t));
    t = sample_transform();
    t.pose.pos.y = nan;
    CHECK(rejected(t));
    t = sample_transform();
    t.pose.pos.x = 1e9f;
    CHECK(rejected(t));
    t = sample_transform();
    t.pose.rot.yaw = inf;
    CHECK(rejected(t));
    t = sample_transform();
    t.pose.vel.z = nan;
    CHECK(rejected(t));
    CHECK(!rejected(sample_transform()));

    AiTransformsMsg ai{1, 2.0, {AiPose{5, {nan, 0.f, 0.f}, {}}}};
    CHECK(!decode(encode(ai)).has_value());
    ai.poses[0].pos = {};
    ai.time = std::numeric_limits<double>::infinity();
    CHECK(!decode(encode(ai)).has_value());

    CustomerSpawnMsg spawn{7, k_no_entity, "/Game/A.A_C", ""};
    CHECK(decode(encode(spawn)).has_value());
    spawn.rot.pitch = nan;
    CHECK(!decode(encode(spawn)).has_value());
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

TEST(protocol_world_messages_validated)
{
    std::optional<Message> m;
    CHECK(!decode(encode(WorldBeginMsg{0, 1, "A_DM.sav", "DemoMapka"})).has_value());
    CHECK(!decode(encode(WorldBeginMsg{k_max_world_size + 1, 1, "A_DM.sav", "DemoMapka"})).has_value());
    CHECK(!decode(encode(WorldBeginMsg{10, 1, "", "DemoMapka"})).has_value());
    CHECK(!decode(encode(WorldChunkMsg{0, {}})).has_value());
    CHECK(!decode(encode(WorldChunkMsg{k_max_world_size, Bytes{1}})).has_value());
    CHECK(!decode(encode(WorldAckMsg{k_max_world_size + 1})).has_value());
    CHECK(decode(encode(WorldBeginMsg{k_max_world_size, 0, "A_DM.sav", ""})).has_value());
    CHECK(decode(encode(WorldChunkMsg{k_max_world_size - 1, Bytes{1}})).has_value());
    CHECK(decode(encode(WorldAckMsg{k_max_world_size})).has_value());
    const auto* hello = decode_as<HelloMsg>(
        encode(HelloMsg{k_protocol_version, "J", "M", GameIdentity{"0.1.0", 1, {}}, HelloPurpose::World}), m);
    CHECK(hello != nullptr && hello->purpose == HelloPurpose::World && hello->room.empty());
    const auto* with_room = decode_as<HelloMsg>(
        encode(HelloMsg{k_protocol_version, "J", "M", GameIdentity{"0.1.0", 1, {}}, HelloPurpose::Play, "abc"}), m);
    CHECK(with_room != nullptr && with_room->room == "abc");
    Bytes bad = encode(HelloMsg{k_protocol_version, "J", "M"});
    bad[bad.size() - 2] = 2;  // no such purpose; the last byte is the empty room's length
    CHECK(!decode(bad).has_value());
}

TEST(protocol_goodbye_reasons)
{
    std::optional<Message> m;
    const auto* bye = decode_as<GoodbyeMsg>(encode(GoodbyeMsg{LeaveReason::LeftWorld}), m);
    CHECK(bye != nullptr && bye->reason == LeaveReason::LeftWorld);
    CHECK(!decode(Bytes{static_cast<std::uint8_t>(MsgType::Goodbye), 0}).has_value());
    CHECK(!decode(Bytes{static_cast<std::uint8_t>(MsgType::Goodbye), 4}).has_value());
    CHECK(!decode(Bytes{static_cast<std::uint8_t>(MsgType::Goodbye)}).has_value());
    CHECK_EQ(std::string(host_leave_text(LeaveReason::LeftWorld)), std::string("the host left the game"));
    CHECK_EQ(std::string(host_leave_text(LeaveReason::Quit)), std::string("the host closed the game"));
    CHECK_EQ(std::string(host_leave_text(LeaveReason::Stopped)), std::string("the host stopped hosting"));
}
