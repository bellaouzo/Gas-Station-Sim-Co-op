#include "PopularitySync.h"

#include "core/Bytes.h"

namespace gsscoop::core
{

bool client_caused(std::uint8_t reason)
{
    return reason == k_renown_player_littering || reason == k_renown_customer_died;
}

Bytes encode_popularity(const PopularityChange& change)
{
    ByteWriter w;
    w.u32(static_cast<std::uint32_t>(change.count));
    w.u8(change.reason);
    return w.take();
}

std::optional<PopularityChange> decode_popularity(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    PopularityChange change;
    change.count = static_cast<std::int32_t>(r.u32());
    change.reason = r.u8();
    if (!r.ok() || !r.at_end() || change.count == 0 || change.count > k_max_popularity_change ||
        change.count < -k_max_popularity_change || !client_caused(change.reason))
    {
        return std::nullopt;
    }
    return change;
}

std::optional<bool> popularity_rose(const PopularityReading& before, const PopularityReading& after)
{
    if (after.level != before.level)
    {
        return after.level > before.level;
    }
    if (after.count != before.count)
    {
        return after.count > before.count;
    }
    return std::nullopt;
}

void LevelUpWatch::observe(std::int32_t level, double now)
{
    if (m_highest && level <= *m_highest)
    {
        return;
    }
    const bool one_up = m_highest && level == *m_highest + 1;
    m_highest = level;
    if (one_up)
    {
        m_waiting = level;
        m_since = now;
        m_map_since.reset();
    }
}

std::optional<std::int32_t> LevelUpWatch::due(bool map_here, double now)
{
    if (!m_waiting)
    {
        return std::nullopt;
    }
    if (map_here && !m_map_since)
    {
        m_map_since = now;
    }
    const bool settled = m_map_since && now - *m_map_since >= k_level_up_settle;
    if (!settled && now - m_since < k_level_up_max_wait)
    {
        return std::nullopt;
    }
    const auto level = m_waiting;
    drop();
    return level;
}

void LevelUpWatch::drop()
{
    m_waiting.reset();
    m_map_since.reset();
}

void LevelUpWatch::reset()
{
    m_highest.reset();
    drop();
}

} // namespace gsscoop::core
