#include "ChallengeSync.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace gsscoop::core
{
namespace
{

const char* kind_name(ChallengeKind kind)
{
    switch (kind)
    {
    case ChallengeKind::PostGame:
        return "timed challenge";
    case ChallengeKind::Objective:
        return "objective challenge";
    case ChallengeKind::Quest:
        return "quest challenge";
    default:
        return "no challenge";
    }
}

void catch_up(const std::vector<ChallengePart>& local, const std::vector<ChallengePart>& host,
              std::vector<ChallengeStep>& out)
{
    for (std::size_t i = 0; i < host.size(); ++i)
    {
        const std::int32_t have = i < local.size() ? local[i].active : 0;
        if (host[i].active != have)
        {
            ChallengeStep step{ChallengeStep::Kind::Add, host[i]};
            step.delta = host[i].active - have;
            out.push_back(step);
        }
    }
}

} // namespace

bool same_challenge(ChallengeKind a_kind, const std::vector<ChallengePart>& a, ChallengeKind b_kind,
                    const std::vector<ChallengePart>& b)
{
    return a_kind == b_kind && std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto& x, const auto& y) {
               return x.stat == y.stat && x.needed == y.needed;
           });
}

std::optional<ChallengeStateMsg> ChallengeBroadcast::observe(const ChallengeReading& reading, double now)
{
    const bool same = m_sent && same_challenge(m_sent->kind, m_sent->parts, reading.kind, reading.parts);
    const bool counted = same && m_sent->parts != reading.parts;
    const bool timer = same && reading.kind == ChallengeKind::PostGame && now - m_sent_at >= k_timer_every;
    if (same && !counted && !timer)
    {
        return std::nullopt;
    }
    if (!same && reading.kind != ChallengeKind::None)
    {
        ++m_serial;
    }
    ChallengeStateMsg msg{m_serial, reading.kind, reading.parts,
                          std::clamp(reading.time_left, 0.f, k_max_challenge_time)};
    if (msg.kind == ChallengeKind::None)
    {
        msg.parts.clear();
        msg.time_left = 0.f;
    }
    m_sent = msg;
    m_sent_at = now;
    return msg;
}

std::vector<ChallengeStep> plan_challenge(const ChallengeReading& local, const ChallengeStateMsg& host, double host_age,
                                          std::uint32_t started)
{
    std::vector<ChallengeStep> out;
    const bool local_running = local.kind != ChallengeKind::None && !local.parts.empty();
    const bool same = same_challenge(local.kind, local.parts, host.kind, host.parts);
    if (host.kind == ChallengeKind::None)
    {
        if (local_running && local.kind == ChallengeKind::PostGame)
        {
            out.push_back({ChallengeStep::Kind::Finish});
        }
        return out;
    }
    if (host.kind != ChallengeKind::PostGame)
    {
        // Quest and objective challenges start with their quest here; only their counts are the host's.
        if (same)
        {
            catch_up(local.parts, host.parts, out);
        }
        else if (local_running && local.kind == ChallengeKind::PostGame)
        {
            out.push_back({ChallengeStep::Kind::Clear});
        }
        return out;
    }
    const float target =
        std::max(host.time_left - static_cast<float>(std::max(host_age, 0.0)), k_challenge_timer_floor);
    if (same)
    {
        catch_up(local.parts, host.parts, out);
        if (std::fabs(local.time_left - target) > k_challenge_timer_slack)
        {
            ChallengeStep step{ChallengeStep::Kind::Timer};
            step.time = target;
            out.push_back(step);
        }
        return out;
    }
    if (host.serial == started)
    {
        return out; // finished here already
    }
    if (local_running)
    {
        out.push_back({ChallengeStep::Kind::Clear});
    }
    for (const auto& part : host.parts)
    {
        ChallengePart fresh = part;
        fresh.active = 0;
        out.push_back({ChallengeStep::Kind::Start, fresh});
    }
    catch_up({}, host.parts, out);
    ChallengeStep timer{ChallengeStep::Kind::Timer};
    timer.time = target;
    out.push_back(timer);
    return out;
}

std::string challenge_text(ChallengeKind kind, const std::vector<ChallengePart>& parts, float time_left)
{
    std::string text = kind_name(kind);
    for (const auto& p : parts)
    {
        text += std::format(", stat {} {}/{}", p.stat, p.active, p.needed);
    }
    if (kind == ChallengeKind::PostGame)
    {
        text += std::format(", {:.0f} s left, +{} popularity", time_left, parts.empty() ? 0 : parts[0].award);
    }
    return text;
}

} // namespace gsscoop::core
