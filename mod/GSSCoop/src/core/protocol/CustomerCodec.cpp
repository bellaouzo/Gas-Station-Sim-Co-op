#include "Codec.h"

#include "core/Bytes.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gsscoop::core
{
namespace
{

std::uint8_t capped_count(std::size_t size)
{
    return static_cast<std::uint8_t>(std::min<std::size_t>(size, 255));
}

} // namespace

void write(ByteWriter& w, const CustomerSpawnMsg& m)
{
    w.u32(m.id);
    w.u32(m.vehicle);
    w.str(m.character_class);
    w.str(m.vehicle_class);
    w.vec3(m.pos);
    w.rot3(m.rot);
    w.vec3(m.vehicle_pos);
    w.rot3(m.vehicle_rot);
    const auto colors = capped_count(m.paint_colors.size());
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
    const auto scalars = capped_count(m.paint_scalars.size());
    w.u8(scalars);
    for (std::size_t i = 0; i < scalars; ++i)
    {
        w.str(m.paint_scalars[i].name);
        w.f32(m.paint_scalars[i].value);
    }
    w.u8(m.vehicle_setup);
}

bool read(ByteReader& r, CustomerSpawnMsg& m)
{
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
            return false;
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
            return false;
        }
        m.paint_scalars.push_back(std::move(s));
    }
    m.vehicle_setup = r.u8();
    if (!plausible_pos(m.pos) || !finite_rot(m.rot) || !plausible_pos(m.vehicle_pos) || !finite_rot(m.vehicle_rot))
    {
        return false;
    }
    return m.id != k_no_entity && m.id != m.vehicle && !m.character_class.empty() &&
           (m.vehicle == k_no_entity) == m.vehicle_class.empty() && m.vehicle_setup <= k_max_vehicle_setup;
}

void write(ByteWriter& w, const CustomerGoneMsg& m)
{
    w.u32(m.id);
}

bool read(ByteReader& r, CustomerGoneMsg& m)
{
    m.id = r.u32();
    return m.id != k_no_entity;
}

void write(ByteWriter& w, const AiTransformsMsg& m)
{
    w.u32(m.seq);
    w.f64(m.time);
    const auto count = capped_count(m.poses.size());
    w.u8(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        w.u32(m.poses[i].id);
        w.vec3(m.poses[i].pos);
        w.rot3(m.poses[i].rot);
        w.u8(m.poses[i].flags);
    }
}

bool read(ByteReader& r, AiTransformsMsg& m)
{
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
        if (p.id == k_no_entity || !plausible_pos(p.pos) || !finite_rot(p.rot))
        {
            return false;
        }
        m.poses.push_back(p);
    }
    return plausible_time(m.time);
}

void write(ByteWriter& w, const CustomerAnimMsg& m)
{
    w.u32(m.id);
    w.u8(static_cast<std::uint8_t>(m.kind));
    w.u32(static_cast<std::uint32_t>(m.anim));
}

std::vector<AiTransformsMsg> split_transforms(const AiTransformsMsg& msg)
{
    std::vector<AiTransformsMsg> parts;
    for (std::size_t i = 0; i < msg.poses.size(); i += k_max_poses_per_packet)
    {
        const std::size_t end = std::min(msg.poses.size(), i + k_max_poses_per_packet);
        AiTransformsMsg part{msg.seq, msg.time, {}};
        part.poses.assign(msg.poses.begin() + static_cast<std::ptrdiff_t>(i),
                          msg.poses.begin() + static_cast<std::ptrdiff_t>(end));
        parts.push_back(std::move(part));
    }
    return parts;
}

bool read(ByteReader& r, CustomerAnimMsg& m)
{
    m.id = r.u32();
    const std::uint8_t kind = r.u8();
    m.anim = static_cast<std::int32_t>(r.u32());
    m.kind = static_cast<CustomerAnimKind>(kind);
    return m.id != k_no_entity && (kind == 1 || kind == 2);
}

void write(ByteWriter& w, const CustomerMontageMsg& m)
{
    w.u32(m.id);
    w.str(m.mesh);
    w.str(m.montage);
    w.f32(m.rate);
    w.f32(m.start);
}

bool read(ByteReader& r, CustomerMontageMsg& m)
{
    m.id = r.u32();
    m.mesh = r.str();
    m.montage = r.str();
    m.rate = r.f32();
    m.start = r.f32();
    return m.id != k_no_entity && !m.mesh.empty() && !m.montage.empty();
}

void write(ByteWriter& w, const CustomerTaskMsg& m)
{
    w.u32(m.id);
    w.str(m.task);
    w.u32(m.target);
    w.u8(m.assistant);
    w.u8(m.result);
    w.f32(m.fuel);
}

bool read(ByteReader& r, CustomerTaskMsg& m)
{
    m.id = r.u32();
    m.task = r.str();
    m.target = r.u32();
    m.assistant = r.u8();
    m.result = r.u8();
    m.fuel = r.f32();
    return m.id != k_no_entity && !m.task.empty() && m.result <= k_task_result_max && std::isfinite(m.fuel) &&
           m.fuel >= 0.f && m.fuel <= k_max_fuel_amount;
}

void write(ByteWriter& w, const CheckoutBasketMsg& m)
{
    w.u32(m.station);
    w.u32(m.customer);
    const auto count = capped_count(m.items.size());
    w.u8(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        w.str(m.items[i].item_class);
        w.u32(static_cast<std::uint32_t>(m.items[i].amount));
    }
}

bool read(ByteReader& r, CheckoutBasketMsg& m)
{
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
            return false;
        }
        m.items.push_back(std::move(item));
    }
    return m.station != k_no_entity && m.customer != k_no_entity;
}

void write(ByteWriter& w, const CheckoutResultMsg& m)
{
    w.u32(m.station);
    w.u32(m.customer);
    w.u8(m.result);
    w.f32(m.money);
}

bool read(ByteReader& r, CheckoutResultMsg& m)
{
    m.station = r.u32();
    m.customer = r.u32();
    m.result = r.u8();
    m.money = r.f32();
    return m.station != k_no_entity && m.customer != k_no_entity && m.result <= k_task_result_max &&
           std::isfinite(m.money) && m.money >= 0.f && m.money <= k_max_checkout_money;
}

} // namespace gsscoop::core
