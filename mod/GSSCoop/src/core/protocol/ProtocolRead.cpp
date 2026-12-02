#include "Protocol.h"

#include "core/Bytes.h"
#include "core/Version.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gsscoop::core
{
namespace
{

PlayerInfo read_player(ByteReader& r)
{
    PlayerInfo p;
    p.id = r.u8();
    p.name = r.str();
    return p;
}

PlayerTransform read_transform(ByteReader& r)
{
    PlayerTransform t;
    t.id = r.u8();
    t.seq = r.u32();
    t.time = r.f64();
    t.pose.pos = r.vec3();
    t.pose.rot = r.rot3();
    t.pose.vel = r.vec3();
    return t;
}

bool read_items(ByteReader& r, std::vector<ShelfItem>& items)
{
    const std::uint8_t count = r.u8();
    for (std::uint8_t i = 0; i < count && r.ok(); ++i)
    {
        ShelfItem it;
        it.item = r.str();
        it.amount = static_cast<std::int32_t>(r.u32());
        if (it.item.empty() || it.amount < 0)
        {
            return false;
        }
        items.push_back(std::move(it));
    }
    return true;
}

bool read_identity(ByteReader& r, GameIdentity& id)
{
    id.mod_version = r.str();
    id.game_build = r.u32();
    const std::uint8_t count = r.u8();
    if (count > k_max_dlcs)
    {
        return false;
    }
    for (std::uint8_t i = 0; i < count && r.ok(); ++i)
    {
        const std::uint32_t dlc = r.u32();
        if (!id.dlcs.empty() && dlc <= id.dlcs.back())
        {
            return false;
        }
        id.dlcs.push_back(dlc);
    }
    return true;
}

std::optional<Message> read_body(MsgType type, ByteReader& r)
{
    switch (type)
    {
    case MsgType::Hello: {
        HelloMsg m;
        m.protocol_version = r.u16();
        if (m.protocol_version != k_protocol_version)
        {
            r.skip_rest();  // the host only needs the version to reject it
            return m;
        }
        m.name = r.str();
        m.map = r.str();
        if (!read_identity(r, m.identity))
        {
            return std::nullopt;
        }
        const std::uint8_t purpose = r.u8();
        if (purpose > static_cast<std::uint8_t>(HelloPurpose::World))
        {
            return std::nullopt;
        }
        m.purpose = static_cast<HelloPurpose>(purpose);
        return m;
    }
    case MsgType::Welcome: {
        WelcomeMsg m;
        m.your_id = r.u8();
        const std::uint8_t count = r.u8();
        for (std::uint8_t i = 0; i < count && r.ok(); ++i)
        {
            m.players.push_back(read_player(r));
        }
        if (!read_identity(r, m.host))
        {
            return std::nullopt;
        }
        return m;
    }
    case MsgType::Reject: {
        RejectMsg m;
        m.reason = static_cast<RejectReason>(r.u8());
        m.message = r.str();
        return m;
    }
    case MsgType::PlayerJoined:
        return PlayerJoinedMsg{read_player(r)};
    case MsgType::PlayerLeft:
        return PlayerLeftMsg{r.u8()};
    case MsgType::PlayerTransform:
        return TransformMsg{read_transform(r)};
    case MsgType::EntityBind: {
        EntityBindMsg m;
        m.id = r.u32();
        const std::uint8_t kind = r.u8();
        m.key = r.str();
        m.pos = r.vec3();
        if (m.id == k_no_entity || (kind != 1 && kind != 2))
        {
            return std::nullopt;
        }
        m.kind = static_cast<EntityKind>(kind);
        return m;
    }
    case MsgType::EntityGone: {
        EntityGoneMsg m{r.u32()};
        if (m.id == k_no_entity)
        {
            return std::nullopt;
        }
        return m;
    }
    case MsgType::MoneyState: {
        const float balance = r.f32();
        return std::isfinite(balance) ? std::optional<Message>(MoneyStateMsg{balance}) : std::nullopt;
    }
    case MsgType::MoneyDelta: {
        const float delta = r.f32();
        return std::isfinite(delta) ? std::optional<Message>(MoneyDeltaMsg{delta}) : std::nullopt;
    }
    case MsgType::TimeSync: {
        TimeSyncMsg m;
        m.days = r.u32();
        m.hours = r.u8();
        m.minutes = r.u8();
        m.time_of_day = r.f32();
        m.sky_time = r.f32();
        m.sky_internal_time = r.f32();
        const bool ok = m.hours < 24 && m.minutes < 60 && std::isfinite(m.time_of_day) && std::isfinite(m.sky_time) &&
                        std::isfinite(m.sky_internal_time);
        return ok ? std::optional<Message>(m) : std::nullopt;
    }
    case MsgType::ShelfContents: {
        ShelfContentsMsg m;
        m.shelf = r.u32();
        if (!read_items(r, m.items))
        {
            return std::nullopt;
        }
        return m.shelf != k_no_entity ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::ShelfStock: {
        ShelfStockMsg m;
        m.shelf = r.u32();
        m.item = r.str();
        m.amount = static_cast<std::int32_t>(r.u32());
        const bool ok = m.shelf != k_no_entity && !m.item.empty() && m.amount >= 0;
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::ShelfDelta: {
        ShelfDeltaMsg m;
        m.shelf = r.u32();
        m.item = r.str();
        m.delta = static_cast<std::int32_t>(r.u32());
        const bool ok = m.shelf != k_no_entity && !m.item.empty() && m.delta != 0;
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::WarehouseContents: {
        WarehouseContentsMsg m;
        if (!read_items(r, m.items))
        {
            return std::nullopt;
        }
        return m;
    }
    case MsgType::WarehouseStock: {
        WarehouseStockMsg m;
        m.item = r.str();
        m.amount = static_cast<std::int32_t>(r.u32());
        const bool ok = !m.item.empty() && m.amount >= 0;
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::WarehouseDelta: {
        WarehouseDeltaMsg m;
        m.item = r.str();
        m.delta = static_cast<std::int32_t>(r.u32());
        const bool ok = !m.item.empty() && m.delta != 0;
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::LockClaim: {
        const NetId station = r.u32();
        return station != k_no_entity ? std::optional<Message>(LockClaimMsg{station}) : std::nullopt;
    }
    case MsgType::LockRelease: {
        const NetId station = r.u32();
        return station != k_no_entity ? std::optional<Message>(LockReleaseMsg{station}) : std::nullopt;
    }
    case MsgType::LockState: {
        LockStateMsg m;
        m.station = r.u32();
        m.holder = r.u8();
        return m.station != k_no_entity ? std::optional<Message>(m) : std::nullopt;
    }
    case MsgType::ActionRequest: {
        ActionRequestMsg m;
        m.request = r.u32();
        m.action = r.u16();
        m.entity = r.u32();
        m.args = r.blob();
        const bool ok = m.request != 0 && m.action != 0;
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::ActionResult: {
        ActionResultMsg m;
        m.request = r.u32();
        const std::uint8_t status = r.u8();
        m.data = r.blob();
        m.status = static_cast<ActionStatus>(status);
        const bool ok = m.request != 0 && status <= static_cast<std::uint8_t>(ActionStatus::BadArgs);
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::CustomerSpawn: {
        CustomerSpawnMsg m;
        m.id = r.u32();
        m.vehicle = r.u32();
        m.character_class = r.str();
        m.vehicle_class = r.str();
        m.pos = r.vec3();
        m.rot = r.rot3();
        m.vehicle_pos = r.vec3();
        m.vehicle_rot = r.rot3();
        const std::uint8_t colors = r.u8();
        for (std::uint8_t i = 0; i < colors && r.ok(); ++i)
        {
            PaintColor c;
            c.name = r.str();
            c.r = r.f32();
            c.g = r.f32();
            c.b = r.f32();
            c.a = r.f32();
            if (c.name.empty())
            {
                return std::nullopt;
            }
            m.paint_colors.push_back(std::move(c));
        }
        const std::uint8_t scalars = r.u8();
        for (std::uint8_t i = 0; i < scalars && r.ok(); ++i)
        {
            PaintScalar s;
            s.name = r.str();
            s.value = r.f32();
            if (s.name.empty())
            {
                return std::nullopt;
            }
            m.paint_scalars.push_back(std::move(s));
        }
        const bool ok = m.id != k_no_entity && m.id != m.vehicle && !m.character_class.empty() &&
                        (m.vehicle == k_no_entity) == m.vehicle_class.empty();
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::AiTransforms: {
        AiTransformsMsg m;
        m.seq = r.u32();
        m.time = r.f64();
        const std::uint8_t count = r.u8();
        for (std::uint8_t i = 0; i < count && r.ok(); ++i)
        {
            AiPose p;
            p.id = r.u32();
            p.pos = r.vec3();
            p.rot = r.rot3();
            p.flags = r.u8();
            if (p.id == k_no_entity)
            {
                return std::nullopt;
            }
            m.poses.push_back(p);
        }
        return m;
    }
    case MsgType::CustomerMontage: {
        CustomerMontageMsg m;
        m.id = r.u32();
        m.mesh = r.str();
        m.montage = r.str();
        m.rate = r.f32();
        m.start = r.f32();
        const bool ok = m.id != k_no_entity && !m.mesh.empty() && !m.montage.empty();
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::CustomerAnim: {
        CustomerAnimMsg m;
        m.id = r.u32();
        const std::uint8_t kind = r.u8();
        m.anim = static_cast<std::int32_t>(r.u32());
        m.kind = static_cast<CustomerAnimKind>(kind);
        const bool ok = m.id != k_no_entity && (kind == 1 || kind == 2);
        return ok ? std::optional<Message>(m) : std::nullopt;
    }
    case MsgType::CheckoutBasket: {
        CheckoutBasketMsg m;
        m.station = r.u32();
        m.customer = r.u32();
        const std::uint8_t count = r.u8();
        for (std::uint8_t i = 0; i < count && r.ok(); ++i)
        {
            BasketItem item;
            item.item_class = r.str();
            item.amount = static_cast<std::int32_t>(r.u32());
            if (item.item_class.empty() || item.amount <= 0)
            {
                return std::nullopt;
            }
            m.items.push_back(std::move(item));
        }
        const bool ok = m.station != k_no_entity && m.customer != k_no_entity;
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::CheckoutResult: {
        CheckoutResultMsg m;
        m.station = r.u32();
        m.customer = r.u32();
        m.result = r.u8();
        m.money = r.f32();
        const bool ok = m.station != k_no_entity && m.customer != k_no_entity && m.result <= k_task_result_max &&
                        std::isfinite(m.money) && m.money >= 0.f && m.money <= k_max_checkout_money;
        return ok ? std::optional<Message>(m) : std::nullopt;
    }
    case MsgType::CustomerTask: {
        CustomerTaskMsg m;
        m.id = r.u32();
        m.task = r.str();
        m.target = r.u32();
        m.assistant = r.u8();
        m.result = r.u8();
        const bool ok = m.id != k_no_entity && !m.task.empty() && m.result <= k_task_result_max;
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::WorldBegin: {
        WorldBeginMsg m;
        m.size = r.u32();
        m.crc = r.u32();
        m.file = r.str();
        m.map = r.str();
        const bool ok = m.size > 0 && m.size <= k_max_world_size && !m.file.empty();
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::WorldChunk: {
        WorldChunkMsg m;
        m.offset = r.u32();
        m.data = r.blob();
        const bool ok = !m.data.empty() && m.offset <= k_max_world_size - m.data.size();
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    case MsgType::WorldAck: {
        const std::uint32_t received = r.u32();
        return received <= k_max_world_size ? std::optional<Message>(WorldAckMsg{received}) : std::nullopt;
    }
    case MsgType::CustomerGone: {
        const NetId id = r.u32();
        return id != k_no_entity ? std::optional<Message>(CustomerGoneMsg{id}) : std::nullopt;
    }
    case MsgType::ActionApplied: {
        ActionAppliedMsg m;
        m.action = r.u16();
        m.entity = r.u32();
        m.by = r.u8();
        m.data = r.blob();
        return m.action != 0 ? std::optional<Message>(std::move(m)) : std::nullopt;
    }
    }
    return std::nullopt;
}

} // namespace

std::optional<Message> decode(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const auto type = static_cast<MsgType>(r.u8());
    if (!r.ok())
    {
        return std::nullopt;
    }
    auto msg = read_body(type, r);
    if (!msg || !r.ok() || !r.at_end())
    {
        return std::nullopt;
    }
    return msg;
}

} // namespace gsscoop::core
