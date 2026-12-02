#include "Codec.h"

#include "core/Bytes.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gsscoop::core
{
namespace
{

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

} // namespace

void write(ByteWriter& w, const MoneyStateMsg& m)
{
    w.f32(m.balance);
}

bool read(ByteReader& r, MoneyStateMsg& m)
{
    m.balance = r.f32();
    return std::isfinite(m.balance);
}

void write(ByteWriter& w, const MoneyDeltaMsg& m)
{
    w.f32(m.delta);
}

bool read(ByteReader& r, MoneyDeltaMsg& m)
{
    m.delta = r.f32();
    return std::isfinite(m.delta);
}

void write(ByteWriter& w, const TimeSyncMsg& m)
{
    w.u32(m.days);
    w.u8(m.hours);
    w.u8(m.minutes);
    w.f32(m.time_of_day);
    w.f32(m.sky_time);
    w.f32(m.sky_internal_time);
}

bool read(ByteReader& r, TimeSyncMsg& m)
{
    m.days = r.u32();
    m.hours = r.u8();
    m.minutes = r.u8();
    m.time_of_day = r.f32();
    m.sky_time = r.f32();
    m.sky_internal_time = r.f32();
    return m.hours < 24 && m.minutes < 60 && std::isfinite(m.time_of_day) && std::isfinite(m.sky_time) &&
           std::isfinite(m.sky_internal_time);
}

void write(ByteWriter& w, const ShelfContentsMsg& m)
{
    w.u32(m.shelf);
    write_items(w, m.items);
}

bool read(ByteReader& r, ShelfContentsMsg& m)
{
    m.shelf = r.u32();
    return read_items(r, m.items) && m.shelf != k_no_entity;
}

void write(ByteWriter& w, const ShelfStockMsg& m)
{
    w.u32(m.shelf);
    w.str(m.item);
    w.u32(static_cast<std::uint32_t>(m.amount));
}

bool read(ByteReader& r, ShelfStockMsg& m)
{
    m.shelf = r.u32();
    m.item = r.str();
    m.amount = static_cast<std::int32_t>(r.u32());
    return m.shelf != k_no_entity && !m.item.empty() && m.amount >= 0;
}

void write(ByteWriter& w, const ShelfDeltaMsg& m)
{
    w.u32(m.shelf);
    w.str(m.item);
    w.u32(static_cast<std::uint32_t>(m.delta));
}

bool read(ByteReader& r, ShelfDeltaMsg& m)
{
    m.shelf = r.u32();
    m.item = r.str();
    m.delta = static_cast<std::int32_t>(r.u32());
    return m.shelf != k_no_entity && !m.item.empty() && m.delta != 0;
}

void write(ByteWriter& w, const WarehouseContentsMsg& m)
{
    write_items(w, m.items);
}

bool read(ByteReader& r, WarehouseContentsMsg& m)
{
    return read_items(r, m.items);
}

void write(ByteWriter& w, const WarehouseStockMsg& m)
{
    w.str(m.item);
    w.u32(static_cast<std::uint32_t>(m.amount));
}

bool read(ByteReader& r, WarehouseStockMsg& m)
{
    m.item = r.str();
    m.amount = static_cast<std::int32_t>(r.u32());
    return !m.item.empty() && m.amount >= 0;
}

void write(ByteWriter& w, const WarehouseDeltaMsg& m)
{
    w.str(m.item);
    w.u32(static_cast<std::uint32_t>(m.delta));
}

bool read(ByteReader& r, WarehouseDeltaMsg& m)
{
    m.item = r.str();
    m.delta = static_cast<std::int32_t>(r.u32());
    return !m.item.empty() && m.delta != 0;
}

void write(ByteWriter& w, const LockClaimMsg& m)
{
    w.u32(m.station);
}

bool read(ByteReader& r, LockClaimMsg& m)
{
    m.station = r.u32();
    return m.station != k_no_entity;
}

void write(ByteWriter& w, const LockReleaseMsg& m)
{
    w.u32(m.station);
}

bool read(ByteReader& r, LockReleaseMsg& m)
{
    m.station = r.u32();
    return m.station != k_no_entity;
}

void write(ByteWriter& w, const LockStateMsg& m)
{
    w.u32(m.station);
    w.u8(m.holder);
}

bool read(ByteReader& r, LockStateMsg& m)
{
    m.station = r.u32();
    m.holder = r.u8();
    return m.station != k_no_entity;
}

} // namespace gsscoop::core
