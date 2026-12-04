#include "EventSync.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace gsscoop::core
{
namespace
{

std::set<std::string> classes_of(const std::vector<RunningEvent>& events)
{
    std::set<std::string> out;
    for (const auto& e : events)
    {
        out.insert(e.event_class);
    }
    return out;
}

} // namespace

std::optional<GameEventsMsg> EventHost::update(const std::vector<RunningEvent>& running)
{
    const bool changed = classes_of(running) != classes_of(m_running);
    m_running = running;
    if (!changed)
    {
        return std::nullopt;
    }
    return GameEventsMsg{m_running};
}

void EventClient::on_events(const GameEventsMsg& msg)
{
    m_synced = true;
    std::map<std::string, RunningEvent> wanted;
    for (const auto& e : msg.running)
    {
        wanted[e.event_class] = e;
    }
    for (auto it = m_starts.begin(); it != m_starts.end();)
    {
        it = wanted.contains(it->first) ? std::next(it) : m_starts.erase(it);
    }
    for (const auto& [cls, e] : m_wanted)
    {
        if (!wanted.contains(cls))
        {
            m_dropped.insert(cls);
        }
    }
    for (auto it = m_started.begin(); it != m_started.end();)
    {
        if (wanted.contains(*it))
        {
            ++it;
            continue;
        }
        m_dropped.insert(*it);
        it = m_started.erase(it);
    }
    m_wanted = std::move(wanted);
}

EventClient::Plan EventClient::plan(const std::set<std::string>& running, const std::set<std::string>& present,
                                    double now)
{
    Plan plan;
    if (!m_synced)
    {
        return plan;
    }
    for (const auto& [cls, e] : m_wanted)
    {
        if (!running.contains(cls) && m_starts[cls] < k_max_starts)
        {
            ++m_starts[cls];
            m_started.insert(cls);
            plan.start.push_back(e);
        }
    }
    std::set<std::string> ending;
    for (const auto& cls : m_dropped)
    {
        if (!m_wanted.contains(cls))
        {
            ending.insert(cls);
        }
    }
    m_dropped.clear();
    for (const auto& cls : running)
    {
        if (!m_wanted.contains(cls))
        {
            ending.insert(cls);
        }
    }
    plan.end.assign(ending.begin(), ending.end());
    for (auto it = m_unwanted_since.begin(); it != m_unwanted_since.end();)
    {
        const bool left = present.contains(it->first) && !m_wanted.contains(it->first);
        it = left ? std::next(it) : m_unwanted_since.erase(it);
    }
    for (const auto& cls : present)
    {
        if (m_wanted.contains(cls))
        {
            continue;
        }
        const auto [it, first] = m_unwanted_since.try_emplace(cls, now);
        if (!first && now - it->second >= k_end_grace)
        {
            plan.force.push_back(cls);
            it->second = now;
        }
    }
    return plan;
}

void EventClient::clear()
{
    m_wanted.clear();
    m_starts.clear();
    m_unwanted_since.clear();
    m_started.clear();
    m_dropped.clear();
    m_synced = false;
}

std::optional<RuinStateMsg> RuinHost::update(std::vector<NetId> with_ruin)
{
    std::sort(with_ruin.begin(), with_ruin.end());
    with_ruin.erase(std::unique(with_ruin.begin(), with_ruin.end()), with_ruin.end());
    if (with_ruin == m_with_ruin)
    {
        return std::nullopt;
    }
    m_with_ruin = std::move(with_ruin);
    return RuinStateMsg{m_with_ruin};
}

void RuinClient::on_state(const RuinStateMsg& msg)
{
    m_synced = true;
    m_wanted = std::set<NetId>(msg.with_ruin.begin(), msg.with_ruin.end());
    for (auto it = m_spawns.begin(); it != m_spawns.end();)
    {
        it = m_wanted.contains(it->first) ? std::next(it) : m_spawns.erase(it);
    }
}

RuinClient::Plan RuinClient::plan(const std::map<NetId, bool>& local)
{
    Plan plan;
    if (!m_synced)
    {
        return plan;
    }
    for (const auto& [id, has] : local)
    {
        const bool wanted = m_wanted.contains(id);
        if (wanted && !has && m_spawns[id] < k_max_spawns)
        {
            ++m_spawns[id];
            plan.spawn.push_back(id);
        }
        else if (!wanted && has)
        {
            plan.remove.push_back(id);
        }
        else if (wanted && has)
        {
            m_spawns.erase(id);
        }
    }
    return plan;
}

void RuinClient::clear()
{
    m_wanted.clear();
    m_spawns.clear();
    m_synced = false;
}

} // namespace gsscoop::core
