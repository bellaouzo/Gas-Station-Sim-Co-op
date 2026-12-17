#include "ChartSync.h"

#include <algorithm>
#include <bit>
#include <set>
#include <utility>

namespace gsscoop::core
{
namespace
{

std::uint32_t bits(float v)
{
    return std::bit_cast<std::uint32_t>(v);
}

const ChartKey* find_key(const ChartScan& scan, std::string_view key)
{
    const auto it = std::ranges::find(scan, key, &ChartKey::key);
    return it == scan.end() ? nullptr : &*it;
}

} // namespace

std::vector<EconomyDayMsg> split_chart_entry(const std::string& key, std::string_view text)
{
    std::vector<EconomyDayMsg> out;
    std::size_t at = 0;
    do
    {
        const std::size_t n = std::min(k_chart_part_size, text.size() - at);
        EconomyDayMsg m;
        m.key = key;
        m.part = static_cast<std::uint8_t>(out.size());
        m.text.assign(text.begin() + static_cast<std::ptrdiff_t>(at),
                      text.begin() + static_cast<std::ptrdiff_t>(at + n));
        at += n;
        m.last = at >= text.size();
        out.push_back(std::move(m));
    } while (at < text.size() && out.size() < k_max_chart_parts);
    if (at < text.size())
    {
        return {}; // too long to send
    }
    return out;
}

std::string chart_map_text(const std::vector<std::pair<std::string, const std::string*>>& entries)
{
    std::string out = "(";
    bool first = true;
    for (const auto& [key, text] : entries)
    {
        if (!text)
        {
            continue;
        }
        if (!std::exchange(first, false))
        {
            out += ',';
        }
        out += "(\"";
        out += key;
        out += "\",";
        out += *text;
        out += ')';
    }
    out += ')';
    return out;
}

ChartSource::Changes ChartSource::scan(const ChartScan& scan)
{
    Changes out;
    // The usual scan: the same keys in the same order, so only the totals are compared.
    if (m_started && std::ranges::equal(scan, m_keys, {}, &ChartKey::key))
    {
        for (std::size_t i = 0; i < scan.size(); ++i)
        {
            if (std::exchange(m_totals[i], bits(scan[i].total)) != bits(scan[i].total))
            {
                out.entries.push_back(scan[i].key);
            }
        }
        return out;
    }
    std::map<std::string_view, std::uint32_t> old;
    for (std::size_t i = 0; i < m_keys.size(); ++i)
    {
        old[m_keys[i]] = m_totals[i];
    }
    std::vector<std::string> keys;
    std::vector<std::uint32_t> totals;
    keys.reserve(scan.size());
    totals.reserve(scan.size());
    for (const ChartKey& k : scan)
    {
        keys.push_back(k.key);
        totals.push_back(bits(k.total));
        const auto was = old.find(k.key);
        if (m_started && (was == old.end() || was->second != bits(k.total)))
        {
            out.entries.push_back(k.key);
        }
    }
    out.keys_changed = m_started;
    m_keys = std::move(keys);
    m_totals = std::move(totals);
    m_started = true;
    return out;
}

void ChartSource::reset()
{
    m_keys.clear();
    m_totals.clear();
    m_started = false;
}

void ChartReplica::on_keys(const std::vector<std::string>& keys)
{
    m_keys = keys;
    m_have_keys = true;
    m_held = false;
    const std::set<std::string_view> listed(m_keys.begin(), m_keys.end());
    std::erase_if(m_entries, [&](const auto& e) { return !listed.contains(e.first); });
}

bool ChartReplica::on_part(const EconomyDayMsg& m)
{
    Entry& e = m_entries[m.key];
    if (m.part == 0)
    {
        e.building.clear();
        e.next_part = 0;
        e.broken = false;
    }
    if (e.broken || m.part != e.next_part)
    {
        e.broken = true;
        return false;
    }
    e.building.append(m.text.begin(), m.text.end());
    ++e.next_part;
    if (!m.last)
    {
        return false;
    }
    e.text = std::move(e.building);
    e.building.clear();
    e.whole = true;
    e.dirty = true;
    m_held = false;
    return true;
}

bool ChartReplica::complete() const
{
    return m_have_keys && std::ranges::all_of(m_keys, [&](const std::string& key) {
               const auto it = m_entries.find(key);
               return it != m_entries.end() && it->second.whole;
           });
}

bool ChartReplica::same_keys(const ChartScan& local) const
{
    return std::ranges::equal(local, m_keys, [](const ChartKey& a, const std::string& b) { return a.key == b; });
}

ChartReplica::Plan ChartReplica::plan(const ChartScan& local) const
{
    Plan out;
    if (m_held || !m_have_keys)
    {
        return out;
    }
    const bool aligned = same_keys(local);
    if (!aligned && complete())
    {
        out.rebuild = true;
        return out;
    }
    for (std::size_t i = 0; i < m_keys.size(); ++i)
    {
        const std::string& key = m_keys[i];
        const auto it = m_entries.find(key);
        // Once the charts match, the local entry sits at the same place as the host's key.
        const ChartKey* here = aligned ? &local[i] : find_key(local, key);
        if (it == m_entries.end() || !it->second.whole || !here)
        {
            continue;
        }
        const Entry& e = it->second;
        if (e.dirty || e.applied_total != bits(here->total))
        {
            out.entries.push_back(key);
        }
    }
    return out;
}

std::string ChartReplica::map_text() const
{
    std::vector<std::pair<std::string, const std::string*>> entries;
    entries.reserve(m_keys.size());
    for (const std::string& key : m_keys)
    {
        entries.emplace_back(key, text(key));
    }
    return chart_map_text(entries);
}

const std::string* ChartReplica::text(std::string_view key) const
{
    const auto it = m_entries.find(key);
    return it != m_entries.end() && it->second.whole ? &it->second.text : nullptr;
}

bool ChartReplica::applied(const Plan& plan, const ChartScan& local)
{
    const auto mark = [&](const std::string& key) {
        const auto it = m_entries.find(key);
        const ChartKey* here = find_key(local, key);
        if (it != m_entries.end() && it->second.whole)
        {
            it->second.dirty = false;
            it->second.applied_total = here ? std::optional(bits(here->total)) : std::nullopt;
        }
    };
    if (!plan.rebuild)
    {
        std::ranges::for_each(plan.entries, mark);
        return true;
    }
    std::ranges::for_each(m_keys, mark);
    if (same_keys(local))
    {
        return true;
    }
    m_held = true;
    return false;
}

void ChartReplica::accept_local(std::string_view key, float total)
{
    const auto it = m_entries.find(key);
    if (it != m_entries.end() && it->second.whole && !it->second.dirty)
    {
        it->second.applied_total = bits(total);
    }
}

void ChartReplica::reset()
{
    m_keys.clear();
    m_entries.clear();
    m_have_keys = false;
    m_held = false;
}

} // namespace gsscoop::core
