#include "Protocol.h"

#include "core/Bytes.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace gsscoop::core
{
namespace
{

template <class... Ts> struct Overloaded : Ts...
{
    using Ts::operator()...;
};

void write_player(ByteWriter& w, const PlayerInfo& p)
{
    w.u8(p.id);
    w.str(p.name);
}

void write_transform(ByteWriter& w, const PlayerTransform& t)
{
    w.u8(t.id);
    w.u32(t.seq);
    w.f64(t.time);
    w.vec3(t.pose.pos);
    w.rot3(t.pose.rot);
    w.vec3(t.pose.vel);
}

void write_items(ByteWriter& w, const std::vector<ShelfItem>& items)
{
    const auto count = static_cast<std::uint8_t>(std::min<std::size_t>(items.size(), 255));
    w.u8(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        w.str(items[i].item);
        w.u32(static_cast<std::uint32_t>(items[i].amount));
    }
}

void write_identity(ByteWriter& w, const GameIdentity& id)
{
    w.str(id.mod_version);
    w.u32(id.game_build);
    const auto count = static_cast<std::uint8_t>(std::min(id.dlcs.size(), k_max_dlcs));
    w.u8(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        w.u32(id.dlcs[i]);
    }
}

} // namespace

const char* reject_reason_text(RejectReason reason)
{
    switch (reason)
    {
    case RejectReason::Version:
        return "different protocol version";
    case RejectReason::MapMismatch:
        return "different map or save";
    case RejectReason::Full:
        return "session is full";
    case RejectReason::GameBuild:
        return "different game version";
    case RejectReason::ModVersion:
        return "different mod version";
    case RejectReason::Kicked:
        return "kicked by host";
    case RejectReason::NoWorld:
        return "the host could not send its save";
    }
    return "rejected by host";
}

std::vector<std::uint32_t> normalize_dlcs(std::vector<std::uint32_t> dlcs)
{
    std::sort(dlcs.begin(), dlcs.end());
    dlcs.erase(std::unique(dlcs.begin(), dlcs.end()), dlcs.end());
    if (dlcs.size() > k_max_dlcs)
    {
        dlcs.resize(k_max_dlcs);
    }
    return dlcs;
}

DlcDiff diff_dlcs(const std::vector<std::uint32_t>& host, const std::vector<std::uint32_t>& client)
{
    DlcDiff diff;
    std::set_difference(host.begin(), host.end(), client.begin(), client.end(), std::back_inserter(diff.only_host));
    std::set_difference(client.begin(), client.end(), host.begin(), host.end(), std::back_inserter(diff.only_client));
    return diff;
}

Bytes encode(const Message& msg)
{
    ByteWriter w;
    std::visit(Overloaded{
                   [&](const HelloMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::Hello));
                       w.u16(m.protocol_version);
                       w.str(m.name);
                       w.str(m.map);
                       write_identity(w, m.identity);
                       w.u8(static_cast<std::uint8_t>(m.purpose));
                   },
                   [&](const WelcomeMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::Welcome));
                       w.u8(m.your_id);
                       w.u8(static_cast<std::uint8_t>(m.players.size()));
                       for (const auto& p : m.players)
                       {
                           write_player(w, p);
                       }
                       write_identity(w, m.host);
                   },
                   [&](const RejectMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::Reject));
                       w.u8(static_cast<std::uint8_t>(m.reason));
                       w.str(m.message);
                   },
                   [&](const PlayerJoinedMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::PlayerJoined));
                       write_player(w, m.player);
                   },
                   [&](const PlayerLeftMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::PlayerLeft));
                       w.u8(m.id);
                   },
                   [&](const TransformMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::PlayerTransform));
                       write_transform(w, m.transform);
                   },
                   [&](const EntityBindMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::EntityBind));
                       w.u32(m.id);
                       w.u8(static_cast<std::uint8_t>(m.kind));
                       w.str(m.key);
                       w.vec3(m.pos);
                   },
                   [&](const EntityGoneMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::EntityGone));
                       w.u32(m.id);
                   },
                   [&](const MoneyStateMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::MoneyState));
                       w.f32(m.balance);
                   },
                   [&](const MoneyDeltaMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::MoneyDelta));
                       w.f32(m.delta);
                   },
                   [&](const TimeSyncMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::TimeSync));
                       w.u32(m.days);
                       w.u8(m.hours);
                       w.u8(m.minutes);
                       w.f32(m.time_of_day);
                       w.f32(m.sky_time);
                       w.f32(m.sky_internal_time);
                   },
                   [&](const ShelfContentsMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::ShelfContents));
                       w.u32(m.shelf);
                       write_items(w, m.items);
                   },
                   [&](const WarehouseContentsMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::WarehouseContents));
                       write_items(w, m.items);
                   },
                   [&](const WarehouseStockMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::WarehouseStock));
                       w.str(m.item);
                       w.u32(static_cast<std::uint32_t>(m.amount));
                   },
                   [&](const WarehouseDeltaMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::WarehouseDelta));
                       w.str(m.item);
                       w.u32(static_cast<std::uint32_t>(m.delta));
                   },
                   [&](const ShelfStockMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::ShelfStock));
                       w.u32(m.shelf);
                       w.str(m.item);
                       w.u32(static_cast<std::uint32_t>(m.amount));
                   },
                   [&](const ShelfDeltaMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::ShelfDelta));
                       w.u32(m.shelf);
                       w.str(m.item);
                       w.u32(static_cast<std::uint32_t>(m.delta));
                   },
                   [&](const LockClaimMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::LockClaim));
                       w.u32(m.station);
                   },
                   [&](const LockReleaseMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::LockRelease));
                       w.u32(m.station);
                   },
                   [&](const LockStateMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::LockState));
                       w.u32(m.station);
                       w.u8(m.holder);
                   },
                   [&](const ActionRequestMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::ActionRequest));
                       w.u32(m.request);
                       w.u16(m.action);
                       w.u32(m.entity);
                       w.blob(m.args);
                   },
                   [&](const ActionResultMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::ActionResult));
                       w.u32(m.request);
                       w.u8(static_cast<std::uint8_t>(m.status));
                       w.blob(m.data);
                   },
                   [&](const CustomerSpawnMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::CustomerSpawn));
                       w.u32(m.id);
                       w.u32(m.vehicle);
                       w.str(m.character_class);
                       w.str(m.vehicle_class);
                       w.vec3(m.pos);
                       w.rot3(m.rot);
                       w.vec3(m.vehicle_pos);
                       w.rot3(m.vehicle_rot);
                       const auto colors = static_cast<std::uint8_t>(std::min<std::size_t>(m.paint_colors.size(), 255));
                       w.u8(colors);
                       for (std::size_t i = 0; i < colors; ++i)
                       {
                           const auto& c = m.paint_colors[i];
                           w.str(c.name);
                           w.f32(c.r);
                           w.f32(c.g);
                           w.f32(c.b);
                           w.f32(c.a);
                       }
                       const auto scalars = static_cast<std::uint8_t>(std::min<std::size_t>(m.paint_scalars.size(), 255));
                       w.u8(scalars);
                       for (std::size_t i = 0; i < scalars; ++i)
                       {
                           w.str(m.paint_scalars[i].name);
                           w.f32(m.paint_scalars[i].value);
                       }
                   },
                   [&](const CustomerGoneMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::CustomerGone));
                       w.u32(m.id);
                   },
                   [&](const AiTransformsMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::AiTransforms));
                       w.u32(m.seq);
                       w.f64(m.time);
                       const auto count = static_cast<std::uint8_t>(std::min<std::size_t>(m.poses.size(), 255));
                       w.u8(count);
                       for (std::size_t i = 0; i < count; ++i)
                       {
                           w.u32(m.poses[i].id);
                           w.vec3(m.poses[i].pos);
                           w.rot3(m.poses[i].rot);
                           w.u8(m.poses[i].flags);
                       }
                   },
                   [&](const CustomerMontageMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::CustomerMontage));
                       w.u32(m.id);
                       w.str(m.mesh);
                       w.str(m.montage);
                       w.f32(m.rate);
                       w.f32(m.start);
                   },
                   [&](const CheckoutBasketMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::CheckoutBasket));
                       w.u32(m.station);
                       w.u32(m.customer);
                       const auto count = static_cast<std::uint8_t>(std::min<std::size_t>(m.items.size(), 255));
                       w.u8(count);
                       for (std::size_t i = 0; i < count; ++i)
                       {
                           w.str(m.items[i].item_class);
                           w.u32(static_cast<std::uint32_t>(m.items[i].amount));
                       }
                   },
                   [&](const CheckoutResultMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::CheckoutResult));
                       w.u32(m.station);
                       w.u32(m.customer);
                       w.u8(m.result);
                       w.f32(m.money);
                   },
                   [&](const CustomerTaskMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::CustomerTask));
                       w.u32(m.id);
                       w.str(m.task);
                       w.u32(m.target);
                       w.u8(m.assistant);
                       w.u8(m.result);
                   },
                   [&](const CustomerAnimMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::CustomerAnim));
                       w.u32(m.id);
                       w.u8(static_cast<std::uint8_t>(m.kind));
                       w.u32(static_cast<std::uint32_t>(m.anim));
                   },
                   [&](const ActionAppliedMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::ActionApplied));
                       w.u16(m.action);
                       w.u32(m.entity);
                       w.u8(m.by);
                       w.blob(m.data);
                   },
                   [&](const WorldBeginMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::WorldBegin));
                       w.u32(m.size);
                       w.u32(m.crc);
                       w.str(m.file);
                       w.str(m.map);
                   },
                   [&](const WorldChunkMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::WorldChunk));
                       w.u32(m.offset);
                       w.blob(m.data);
                   },
                   [&](const WorldAckMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::WorldAck));
                       w.u32(m.received);
                   },
               },
               msg);
    return w.take();
}

} // namespace gsscoop::core
