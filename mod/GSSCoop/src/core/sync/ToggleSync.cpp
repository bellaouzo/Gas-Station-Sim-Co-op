#include "ToggleSync.h"

#include "core/Bytes.h"
#include "core/protocol/Checks.h"

#include <cmath>

namespace gsscoop::core
{

ToggleKey toggle_key(std::uint8_t row, const Vec3& pos)
{
    const auto cm = [](float v) { return static_cast<std::int32_t>(std::lround(v)); };
    return {row, cm(pos.x), cm(pos.y), cm(pos.z)};
}

bool ToggleBroadcast::changed(const ToggleState& s)
{
    const auto [it, added] = m_sent.try_emplace(toggle_key(s.row, s.pos), s.state);
    if (added)
    {
        return true;
    }
    if (it->second == s.state)
    {
        return false;
    }
    it->second = s.state;
    return true;
}

void ToggleTargets::set(const ToggleState& s)
{
    Target& t = m_targets[toggle_key(s.row, s.pos)];
    if (t.state.state != s.state)
    {
        t.attempts = 0;
        t.next = 0.0;
    }
    t.state = s;
}

std::vector<ToggleState> ToggleTargets::all() const
{
    std::vector<ToggleState> out;
    out.reserve(m_targets.size());
    for (const auto& [key, t] : m_targets)
    {
        out.push_back(t.state);
    }
    return out;
}

ToggleStep ToggleTargets::step(const ToggleKey& key, std::uint8_t local, bool can_write, double now, bool latched)
{
    const auto it = m_targets.find(key);
    if (it == m_targets.end())
    {
        return ToggleStep::Done;
    }
    Target& t = it->second;
    if (local == t.state.state || (latched && local != 0 && t.state.state == 0))
    {
        t.attempts = 0;
        t.next = 0.0;
        return ToggleStep::Done;
    }
    if (now < t.next)
    {
        return ToggleStep::Wait;
    }
    if (t.attempts == 0)
    {
        t.attempts = 1;
        t.next = now + k_settle;
        return ToggleStep::Apply;
    }
    t.next = now + k_retry;
    if (t.attempts == 1 && can_write)
    {
        t.attempts = 2;
        return ToggleStep::Write;
    }
    t.attempts = 2;
    return ToggleStep::Apply;
}

Bytes encode_toggle_click(const ToggleClickArgs& args)
{
    ByteWriter w;
    w.u8(args.row);
    w.vec3(args.pos);
    w.u8(args.unlock ? 1 : 0);
    return w.take();
}

std::optional<ToggleClickArgs> decode_toggle_click(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    ToggleClickArgs args;
    args.row = r.u8();
    args.pos = r.vec3();
    const std::uint8_t flags = r.u8();
    if (!r.ok() || !r.at_end() || args.row >= k_max_toggle_rows || !plausible_pos(args.pos) || flags > 1)
    {
        return std::nullopt;
    }
    args.unlock = flags != 0;
    return args;
}

} // namespace gsscoop::core
