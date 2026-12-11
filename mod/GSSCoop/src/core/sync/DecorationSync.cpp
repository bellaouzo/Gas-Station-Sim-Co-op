#include "DecorationSync.h"

#include "core/Bytes.h"
#include "core/protocol/BuildingMessages.h"

#include <algorithm>

namespace gsscoop::core
{
namespace
{

bool has(std::span<const std::string> sorted, const std::string& name)
{
    return std::binary_search(sorted.begin(), sorted.end(), name);
}

} // namespace

Bytes encode_toggle_arg(const DecorationToggle& toggle)
{
    ByteWriter w;
    w.str(toggle.map);
    w.u8(toggle.hidden ? 1 : 0);
    return w.take();
}

std::optional<DecorationToggle> decode_toggle_arg(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    DecorationToggle out;
    out.map = r.str();
    const std::uint8_t hidden = r.u8();
    if (!r.ok() || !r.at_end() || out.map.empty() || hidden > 1)
    {
        return std::nullopt;
    }
    out.hidden = hidden == 1;
    return out;
}

std::vector<std::string> normalize_hidden(std::vector<std::string> names)
{
    std::erase_if(names, [](const std::string& n) { return n.empty(); });
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    if (names.size() > k_max_hidden_decorations)
    {
        names.resize(k_max_hidden_decorations);
    }
    return names;
}

std::vector<DecorationToggle> hidden_changes(std::span<const std::string> target, std::span<const std::string> local,
                                             const std::set<std::string>& skip)
{
    std::vector<DecorationToggle> out;
    for (const auto& name : target)
    {
        if (!has(local, name) && !skip.contains(name))
        {
            out.push_back({name, true});
        }
    }
    for (const auto& name : local)
    {
        if (!has(target, name) && !skip.contains(name))
        {
            out.push_back({name, false});
        }
    }
    return out;
}

void HiddenFollower::on_host(std::vector<std::string> hidden)
{
    m_host = normalize_hidden(std::move(hidden));
    m_due = true;
}

std::vector<DecorationToggle> HiddenFollower::local(std::vector<std::string> hidden)
{
    hidden = normalize_hidden(std::move(hidden));
    if (!m_last)
    {
        m_last = std::move(hidden);
        return {};
    }
    std::vector<DecorationToggle> out;
    for (auto& t : hidden_changes(hidden, *m_last, m_asking))
    {
        if (m_host && has(*m_host, t.map) == t.hidden)
        {
            continue;
        }
        m_asking.insert(t.map);
        out.push_back(std::move(t));
    }
    m_last = std::move(hidden);
    return out;
}

void HiddenFollower::answered(const DecorationToggle& toggle, bool accepted)
{
    m_asking.erase(toggle.map);
    if (!accepted || !m_host)
    {
        m_due = true;
        return;
    }
    auto& host = *m_host;
    const auto at = std::lower_bound(host.begin(), host.end(), toggle.map);
    const bool there = at != host.end() && *at == toggle.map;
    if (toggle.hidden && !there)
    {
        host.insert(at, toggle.map);
    }
    else if (!toggle.hidden && there)
    {
        host.erase(at);
    }
}

std::vector<DecorationToggle> HiddenFollower::take_due(const std::vector<std::string>& hidden)
{
    if (!m_due || !m_host)
    {
        return {};
    }
    m_due = false;
    return hidden_changes(*m_host, normalize_hidden(hidden), m_asking);
}

void HiddenFollower::clear()
{
    m_host.reset();
    m_last.reset();
    m_asking.clear();
    m_due = false;
}

} // namespace gsscoop::core
