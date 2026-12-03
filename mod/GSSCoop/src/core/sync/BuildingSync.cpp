#include "BuildingSync.h"

#include "core/Bytes.h"

#include <algorithm>
#include <cctype>

namespace gsscoop::core
{

Bytes encode_name_arg(std::string_view name)
{
    ByteWriter w;
    w.str(name);
    return w.take();
}

std::optional<std::string> decode_name_arg(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    std::string name = r.str();
    if (!r.ok() || !r.at_end() || name.empty())
    {
        return std::nullopt;
    }
    return name;
}

Bytes encode_level_arg(std::int32_t level)
{
    ByteWriter w;
    w.u32(static_cast<std::uint32_t>(level));
    return w.take();
}

std::optional<std::int32_t> decode_level_arg(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const auto level = static_cast<std::int32_t>(r.u32());
    if (!r.ok() || !r.at_end() || level < 1 || level > k_max_building_level)
    {
        return std::nullopt;
    }
    return level;
}

BuildingLevels::Seen BuildingLevels::observe(NetId building, std::int32_t level)
{
    const auto [it, added] = m_levels.try_emplace(building, level);
    if (added)
    {
        return Seen::First;
    }
    if (it->second == level)
    {
        return Seen::Same;
    }
    it->second = level;
    return Seen::Changed;
}

std::vector<BuildingLevelMsg> BuildingLevels::snapshot() const
{
    std::vector<BuildingLevelMsg> out;
    for (const auto& [id, level] : m_levels)
    {
        out.push_back(BuildingLevelMsg{id, level, false});
    }
    return out;
}

LevelStep level_step(std::int32_t local, const BuildingLevelMsg& msg)
{
    if (msg.level == local)
    {
        return LevelStep::None;
    }
    if (msg.level < local)
    {
        return LevelStep::Ahead;
    }
    return msg.upgrade && msg.level == local + 1 ? LevelStep::Upgrade : LevelStep::Load;
}

void BuildingFollower::on_host(const BuildingLevelMsg& msg)
{
    m_waiting[msg.building] = msg;
    m_host[msg.building] = msg.level;
}

std::optional<std::int32_t> BuildingFollower::local(NetId building, std::int32_t level)
{
    const auto [base, first] = m_baseline.try_emplace(building, level);
    if (first || level <= base->second)
    {
        return std::nullopt;
    }
    if (const auto host = m_host.find(building); host != m_host.end() && level <= host->second)
    {
        return std::nullopt;
    }
    if (const auto done = m_reported.find(building); done != m_reported.end() && level <= done->second)
    {
        return std::nullopt;
    }
    m_reported[building] = level;
    return level;
}

void BuildingFollower::clear()
{
    m_waiting.clear();
    m_host.clear();
    m_baseline.clear();
    m_reported.clear();
}

std::vector<std::string> NameSet::added(const std::vector<std::string>& current)
{
    std::vector<std::string> out;
    const bool first = !m_seeded;
    m_seeded = true;
    for (const auto& name : current)
    {
        if (m_names.insert(name).second && !first)
        {
            out.push_back(name);
        }
    }
    return out;
}

void NameSet::clear()
{
    m_names.clear();
    m_seeded = false;
}

std::vector<std::string> MapFollower::local(const std::vector<std::string>& names)
{
    std::vector<std::string> out;
    if (!m_seeded)
    {
        m_seeded = true;
        m_baseline.insert(names.begin(), names.end());
        return out;
    }
    for (const auto& name : names)
    {
        if (!m_baseline.contains(name) && !m_host.contains(name) && m_reported.insert(name).second)
        {
            out.push_back(name);
        }
    }
    return out;
}

void MapFollower::clear()
{
    m_host.clear();
    m_baseline.clear();
    m_reported.clear();
    m_seeded = false;
}

void LevelTracker::track(const std::vector<std::string>& names)
{
    m_tracked.insert(names.begin(), names.end());
}

std::optional<LevelStateMsg> LevelTracker::observe(const std::string& name, StreamState state, double now)
{
    const auto it = m_sent.find(name);
    if (it != m_sent.end() && it->second == state)
    {
        return std::nullopt;
    }
    if (!window_open(now))
    {
        if (it == m_sent.end())
        {
            m_sent.emplace(name, state);
        }
        return std::nullopt;
    }
    m_sent[name] = state;
    return LevelStateMsg{name, state.loaded, state.visible};
}

void LevelTracker::clear()
{
    m_tracked.clear();
    m_sent.clear();
    m_window_until = -1.0;
}

std::string short_level_name(std::string_view package)
{
    const auto slash = package.rfind('/');
    if (slash != std::string_view::npos)
    {
        package.remove_prefix(slash + 1);
    }
    const auto dot = package.find('.');
    return std::string(package.substr(0, dot));
}

bool same_level(std::string_view a, std::string_view b)
{
    const std::string x = short_level_name(a);
    const std::string y = short_level_name(b);
    return std::equal(x.begin(), x.end(), y.begin(), y.end(), [](char l, char r) {
        return std::tolower(static_cast<unsigned char>(l)) == std::tolower(static_cast<unsigned char>(r));
    });
}

} // namespace gsscoop::core
