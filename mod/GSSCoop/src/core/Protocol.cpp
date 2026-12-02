#include "Protocol.h"

#include "Bytes.h"

#include <algorithm>
#include <cmath>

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

PlayerInfo read_player(ByteReader& r)
{
    PlayerInfo p;
    p.id = r.u8();
    p.name = r.str();
    return p;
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

std::optional<Message> read_body(MsgType type, ByteReader& r)
{
    switch (type)
    {
    case MsgType::Hello: {
        HelloMsg m;
        m.protocol_version = r.u16();
        m.name = r.str();
        m.map = r.str();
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
        const bool ok = m.id != k_no_entity && m.id != m.vehicle && !m.character_class.empty() &&
                        (m.vehicle == k_no_entity) == m.vehicle_class.empty();
        return ok ? std::optional<Message>(std::move(m)) : std::nullopt;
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

Bytes encode(const Message& msg)
{
    ByteWriter w;
    std::visit(Overloaded{
                   [&](const HelloMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::Hello));
                       w.u16(m.protocol_version);
                       w.str(m.name);
                       w.str(m.map);
                   },
                   [&](const WelcomeMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::Welcome));
                       w.u8(m.your_id);
                       w.u8(static_cast<std::uint8_t>(m.players.size()));
                       for (const auto& p : m.players)
                       {
                           write_player(w, p);
                       }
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
                   },
                   [&](const CustomerGoneMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::CustomerGone));
                       w.u32(m.id);
                   },
                   [&](const ActionAppliedMsg& m) {
                       w.u8(static_cast<std::uint8_t>(MsgType::ActionApplied));
                       w.u16(m.action);
                       w.u32(m.entity);
                       w.u8(m.by);
                       w.blob(m.data);
                   },
               },
               msg);
    return w.take();
}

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
