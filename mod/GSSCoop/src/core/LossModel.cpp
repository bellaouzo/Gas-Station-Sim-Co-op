#include "LossModel.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace gsscoop::core
{

LossModel::LossModel(const LossPolicy& policy)
    : m_policy(policy), m_rng(policy.seed), m_last_reliable_due(std::numeric_limits<double>::lowest())
{
}

bool LossModel::roll(double percent)
{
    if (percent <= 0)
    {
        return false;
    }
    return std::uniform_real_distribution<double>(0.0, 100.0)(m_rng) < percent;
}

double LossModel::unreliable_delay()
{
    if (m_policy.jitter <= 0)
    {
        return m_policy.lag;
    }
    const double offset = std::uniform_real_distribution<double>(-m_policy.jitter, m_policy.jitter)(m_rng);
    return std::max(0.0, m_policy.lag + offset);
}

void LossModel::push(PeerId peer, Bytes data, Channel channel, double now)
{
    if (channel == Channel::Reliable)
    {
        // a clock that steps back must not let a later reliable packet overtake an earlier one
        m_last_reliable_due = std::max(m_last_reliable_due, now + m_policy.lag);
        m_held.emplace(m_last_reliable_due, HeldPacket{peer, std::move(data), channel});
        return;
    }
    if (roll(m_policy.loss_percent))
    {
        return;
    }
    if (roll(m_policy.duplicate_percent))
    {
        m_held.emplace(now + unreliable_delay(), HeldPacket{peer, data, channel});
    }
    m_held.emplace(now + unreliable_delay(), HeldPacket{peer, std::move(data), channel});
}

std::vector<HeldPacket> LossModel::take_due(double now)
{
    std::vector<HeldPacket> out;
    const auto end = m_held.upper_bound(now);
    for (auto it = m_held.begin(); it != end; ++it)
    {
        out.push_back(std::move(it->second));
    }
    m_held.erase(m_held.begin(), end);
    return out;
}

std::vector<HeldPacket> LossModel::take_peer(PeerId peer)
{
    std::vector<HeldPacket> out;
    for (auto it = m_held.begin(); it != m_held.end();)
    {
        if (it->second.peer == peer)
        {
            out.push_back(std::move(it->second));
            it = m_held.erase(it);
        }
        else
        {
            ++it;
        }
    }
    return out;
}

std::vector<HeldPacket> LossModel::take_all()
{
    std::vector<HeldPacket> out;
    out.reserve(m_held.size());
    for (auto& [due, packet] : m_held)
    {
        out.push_back(std::move(packet));
    }
    m_held.clear();
    return out;
}

} // namespace gsscoop::core
