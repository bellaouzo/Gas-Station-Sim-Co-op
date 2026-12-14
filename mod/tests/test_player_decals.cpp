#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/Protocol.h"
#include "core/sync/PlayerDecalSync.h"

#include <cmath>
#include <limits>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_free = "/Game/Decals/Free_DecalToPaint_BP_Child.Free_DecalToPaint_BP_Child_C";
const std::string k_text = "/Game/Decals/TextDecal_BP.TextDecal_BP_C";

PlayerDecalLook sticker(const std::string& cls, float x)
{
    PlayerDecalLook look;
    look.decal_class = cls;
    look.actor.pos = {x, 200.f, 150.f};
    look.wall = {x, 210.f, 150.f};
    return look;
}

LitterSeen seen(EntityHandle h, const std::string& cls, float x)
{
    return LitterSeen{h, place_of(cls, Vec3{x, 200.f, 150.f}), true};
}

} // namespace

TEST(player_decal_place_is_the_actor_position)
{
    PlayerDecalLook look = sticker(k_text, 30.f);
    look.component.pos = {0.f, 0.f, 99.f};
    const LitterRecord r = place_of(look);
    CHECK_EQ(r.item_class, k_text);
    CHECK_EQ(r.pos.x, 30.f);
    CHECK_EQ(r.pos.z, 150.f);
    CHECK(!r.decal.has_value());
}

TEST(player_decal_table_keeps_looks_with_ids)
{
    PlayerDecalSync s;
    PlayerDecalLook look = sticker(k_text, 0.f);
    look.text = "Open 24h";
    s.put(7, look);
    s.bind(7, 70);
    CHECK_EQ(s.size(), std::size_t{1});
    CHECK(s.find(7) != nullptr);
    CHECK_EQ(s.find(7)->text, std::string("Open 24h"));
    CHECK_EQ(s.id_of(70), NetId{7});
    s.remove(7);
    CHECK(s.find(7) == nullptr);
    CHECK_EQ(s.id_of(70), k_no_entity);
    CHECK_EQ(s.size(), std::size_t{0});
}

TEST(player_decal_scan_finds_removed_and_new_stickers)
{
    PlayerDecalSync s;
    s.put(1, sticker(k_free, 0.f));
    s.bind(1, 10);
    s.put(2, sticker(k_free, 100.f));
    s.bind(2, 11);
    const std::vector<LitterSeen> scan{seen(10, k_free, 0.f), seen(12, k_text, 50.f)};
    const auto gone = s.vanished(scan);
    CHECK_EQ(gone.size(), std::size_t{1});
    CHECK_EQ(gone.front(), NetId{2});
    const auto fresh = s.strangers(scan);
    CHECK_EQ(fresh.size(), std::size_t{1});
    CHECK_EQ(fresh.front().handle, EntityHandle{12});
}

TEST(player_decal_bind_nearby_pairs_class_and_place)
{
    PlayerDecalSync s;
    s.put(1, sticker(k_free, 0.f));
    s.put(2, sticker(k_text, 0.f));
    s.put(3, sticker(k_free, 500.f));
    const std::vector<LitterSeen> scan{seen(20, k_free, 4.f), seen(21, k_text, 30.f), seen(22, k_free, 501.f)};
    const auto left = s.bind_nearby(scan, 10.f);
    CHECK_EQ(s.id_of(20), NetId{1});
    CHECK_EQ(s.id_of(22), NetId{3});
    CHECK_EQ(s.id_of(21), k_no_entity); // 30 cm off: another sticker
    CHECK_EQ(left.size(), std::size_t{1});
    CHECK_EQ(left.front(), NetId{2});
    CHECK(s.bind_nearby(scan, 10.f).size() == 1); // bound ones stay bound
}

TEST(player_decal_announce_token_binds_the_own_actor)
{
    PlayerDecalSync s;
    const std::uint32_t token = s.next_token(3);
    CHECK_EQ(token >> 24, std::uint32_t{3});
    s.expect(token, 44);
    const auto h = s.take_token(token);
    CHECK(h.has_value());
    CHECK_EQ(*h, EntityHandle{44});
    CHECK(!s.take_token(token).has_value());
}

TEST(player_decal_look_rejects_garbage)
{
    PlayerDecalLook ok = sticker(k_free, 0.f);
    CHECK(ok.valid());
    PlayerDecalLook no_class = ok;
    no_class.decal_class.clear();
    CHECK(!no_class.valid());
    PlayerDecalLook nan_colour = ok;
    nan_colour.colour2.g = std::numeric_limits<float>::quiet_NaN();
    CHECK(!nan_colour.valid());
    PlayerDecalLook far = ok;
    far.actor.pos.x = 1e9f;
    CHECK(!far.valid());
    PlayerDecalLook bad_turn = ok;
    bad_turn.component.qw = std::numeric_limits<float>::infinity();
    CHECK(!bad_turn.valid());
    CHECK(!(PlayerDecalSpawnMsg{k_no_entity, 0, ok}.valid()));
    CHECK(!(PlayerDecalAnnounceMsg{0, ok}.valid()));
}

TEST(player_decal_spawn_round_trips_every_field)
{
    PlayerDecalLook look = sticker(k_text, -40.5f);
    look.actor = DecalTransform{0.f, 0.f, 0.7071f, 0.7071f, {-40.5f, 200.f, 150.f}, {1.f, 2.f, 3.f}};
    look.component = DecalTransform{0.5f, -0.5f, 0.5f, 0.5f, {0.f, 0.f, 3.f}, {0.25f, 1.f, 1.f}};
    look.sort_order = -2;
    look.text = "Gas & Go";
    look.colour1 = DecalColour{0.1f, 0.2f, 0.3f, 0.4f};
    look.colour3 = DecalColour{1.f, 0.f, 0.5f, 1.f};
    look.cleaned = true;
    const auto back = decode(encode(PlayerDecalSpawnMsg{9, 0x01000005u, look}));
    CHECK(back.has_value());
    const auto* msg = back ? std::get_if<PlayerDecalSpawnMsg>(&*back) : nullptr;
    CHECK(msg != nullptr);
    if (msg)
    {
        CHECK_EQ(msg->id, NetId{9});
        CHECK_EQ(msg->token, 0x01000005u);
        CHECK_EQ(msg->look.decal_class, k_text);
        CHECK_EQ(msg->look.text, std::string("Gas & Go"));
        CHECK_EQ(msg->look.sort_order, -2);
        CHECK_EQ(msg->look.actor.qz, 0.7071f);
        CHECK_EQ(msg->look.actor.scale.z, 3.f);
        CHECK_EQ(msg->look.component.pos.z, 3.f);
        CHECK_EQ(msg->look.colour1.b, 0.3f);
        CHECK_EQ(msg->look.colour3.g, 0.f);
        CHECK(msg->look.cleaned);
        CHECK(!msg->look.loaded);
    }
}
