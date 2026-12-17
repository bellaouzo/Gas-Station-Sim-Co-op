#include "WallSwapSync.h"

#include "core/protocol/Fields.h"

namespace gsscoop::core
{

Bytes encode_swap(const WallSwapArgs& args)
{
    ByteWriter w;
    write(w, args);
    return w.take();
}

std::optional<WallSwapArgs> decode_swap(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    WallSwapArgs args;
    if (!read(r, args) || !r.ok() || !r.at_end())
    {
        return std::nullopt;
    }
    return args;
}

bool same_part(const WallLook& a, const WallLook& b)
{
    return a.part_class == b.part_class && a.mesh == b.mesh && a.material0 == b.material0 && a.material1 == b.material1;
}

void WallSwapSync::clear()
{
    m_seen.clear();
    m_scan = 0;
    m_scanned = false;
    m_touched.clear();
    m_applying.clear();
    m_host.clear();
}

void WallSwapSync::touched(const std::string& slot, double now)
{
    m_touched[slot] = now;
}

void WallSwapSync::applying(const std::string& slot, double now)
{
    m_applying[slot] = now;
}

bool WallSwapSync::within(const std::map<std::string, double>& times, const std::string& slot, double now,
                          double window)
{
    auto it = times.find(slot);
    return it != times.end() && now - it->second <= window;
}

std::vector<WallSeen> WallSwapSync::scan(const std::vector<WallSeen>& seen, double now)
{
    std::vector<WallSeen> out;
    ++m_scan;
    std::size_t places = 0;
    for (const WallSeen& s : seen)
    {
        const auto [it, added] = m_seen.try_emplace(s.slot);
        Place& place = it->second;
        if (place.scan != m_scan)
        {
            place.fresh = added;
            place.before = place.handle;
            place.scan = m_scan;
            ++places;
        }
        place.handle = s.handle;
        if (!m_scanned || place.fresh || place.before == s.handle)
        {
            continue;
        }
        if (within(m_applying, s.slot, now, k_apply_window))
        {
            m_applying.erase(s.slot);
            continue;
        }
        if (s.changed && within(m_touched, s.slot, now, k_touch_window))
        {
            out.push_back(s);
        }
    }
    if (places != m_seen.size())
    {
        std::erase_if(m_seen, [this](const auto& p) { return p.second.scan != m_scan; });
    }
    m_scanned = true;
    std::erase_if(m_touched, [&](const auto& t) { return now - t.second > k_touch_window; });
    std::erase_if(m_applying, [&](const auto& t) { return now - t.second > k_apply_window; });
    return out;
}

void WallSwapSync::on_host(const std::string& slot, const WallLook& look)
{
    m_host[slot] = Remote{look, 0};
}

void WallSwapSync::made(const std::string& slot)
{
    if (auto it = m_host.find(slot); it != m_host.end())
    {
        it->second.tries = k_max_tries;
    }
}

std::optional<WallLook> WallSwapSync::host_look(const std::string& slot) const
{
    auto it = m_host.find(slot);
    return it == m_host.end() ? std::nullopt : std::optional<WallLook>(it->second.look);
}

std::vector<std::pair<std::string, WallLook>> WallSwapSync::due(const std::vector<WallSeen>& seen,
                                                                const std::set<std::string>& busy)
{
    std::vector<std::pair<std::string, WallLook>> out;
    for (const WallSeen& s : seen)
    {
        auto it = m_host.find(s.slot);
        if (it == m_host.end() || busy.contains(s.slot) || same_part(s.look, it->second.look) ||
            it->second.tries >= k_max_tries)
        {
            continue;
        }
        ++it->second.tries;
        out.emplace_back(s.slot, it->second.look);
    }
    return out;
}

} // namespace gsscoop::core
