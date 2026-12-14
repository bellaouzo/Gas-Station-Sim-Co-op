#include "LitterPushes.h"

#include "core/sync/Interpolator.h"

#include <algorithm>
#include <iterator>

namespace gsscoop::core
{

void LitterPushes::start(NetId id, double now, const Pose& pose)
{
    auto [it, fresh] = m_out.try_emplace(id);
    Out& out = it->second;
    if (fresh)
    {
        out.from = pose;
    }
    out.started = now;
    out.rest.start(now, pose.pos, pose.rot);
}

std::vector<NetId> LitterPushes::pushed() const
{
    std::vector<NetId> out;
    out.reserve(m_out.size());
    for (const auto& [id, push] : m_out)
    {
        out.push_back(id);
    }
    return out;
}

std::optional<LitterPushes::Send> LitterPushes::sample(NetId id, double now, const Pose& pose, PlayerId local)
{
    const auto it = m_out.find(id);
    if (it == m_out.end())
    {
        return std::nullopt;
    }
    Out& out = it->second;
    const bool still = out.rest.sample(now, pose.pos, pose.rot) && now - out.started >= k_min_watch;
    out.moved = out.moved || pose_moved(pose.pos, pose.rot, out.from.pos, out.from.rot, k_moved_cm, k_moved_deg);
    if (still)
    {
        const bool moved = out.moved;
        m_out.erase(it);
        if (!moved)
        {
            return std::nullopt;
        }
        return Send{LitterPushMsg{local, id, pose.pos, pose.rot, ++m_seq, true}, Channel::Reliable};
    }
    if (!out.moved || !out.gate.due(now, k_interval, pose.pos, pose.rot))
    {
        return std::nullopt;
    }
    return Send{LitterPushMsg{local, id, pose.pos, pose.rot, ++m_seq, false}, Channel::Unreliable};
}

bool LitterPushes::take(const LitterPushMsg& msg, double now, bool host)
{
    std::uint32_t& last = m_seen[{msg.sender, msg.id}];
    if (msg.seq <= last)
    {
        return false;
    }
    last = msg.seq;
    if (!host)
    {
        m_out.erase(msg.id);
        return true;
    }
    if (pushing(msg.id))
    {
        return false;
    }
    Claim& claim = m_claims[msg.id];
    const bool held = claim.sender != k_no_player && !claim.rested && now - claim.heard < k_claim;
    if (held && claim.sender != msg.sender)
    {
        return false;
    }
    claim = Claim{msg.sender, now, msg.rest};
    return true;
}

void LitterPushes::glide(NetId id, double now, const Pose& from, const Pose& to)
{
    m_glides[id] = Glide{from, to, now};
}

std::vector<std::pair<NetId, Pose>> LitterPushes::shown(double now)
{
    std::vector<std::pair<NetId, Pose>> out;
    out.reserve(m_glides.size());
    for (auto it = m_glides.begin(); it != m_glides.end();)
    {
        const double t = std::clamp((now - it->second.start) / k_glide, 0.0, 1.0);
        out.emplace_back(it->first, lerp_pose(it->second.from, it->second.to, static_cast<float>(t)));
        it = t >= 1.0 ? m_glides.erase(it) : std::next(it);
    }
    return out;
}

void LitterPushes::forget(NetId id)
{
    m_out.erase(id);
    m_claims.erase(id);
    m_glides.erase(id);
}

void LitterPushes::forget_player(PlayerId id)
{
    std::erase_if(m_seen, [id](const auto& entry) { return entry.first.first == id; });
    std::erase_if(m_claims, [id](const auto& entry) { return entry.second.sender == id; });
}

void LitterPushes::clear()
{
    m_out.clear();
    m_claims.clear();
    m_glides.clear();
    m_seen.clear();
}

} // namespace gsscoop::core
