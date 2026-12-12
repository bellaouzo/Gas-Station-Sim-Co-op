#include "QuestSync.h"

#include <algorithm>

namespace gsscoop::core
{

bool QuestBroadcast::changed(const std::vector<QuestLine>& lines)
{
    if (m_last && *m_last == lines)
    {
        return false;
    }
    m_last = lines;
    return true;
}

const QuestLine* find_line(std::span<const QuestLine> lines, const std::string& line)
{
    const auto it = std::find_if(lines.begin(), lines.end(), [&](const QuestLine& l) { return l.line == line; });
    return it == lines.end() ? nullptr : &*it;
}

QuestStep plan_line(const QuestLine& host, const QuestLine* local, bool host_done_here)
{
    if (!local)
    {
        return QuestStep::Missing;
    }
    if (host.objective.empty() || local->objective.empty())
    {
        return QuestStep::None;
    }
    if (host.objective == local->objective)
    {
        const bool counts = host.max > 0;
        return counts && (host.progress != local->progress || host.max != local->max) ? QuestStep::SetProgress
                                                                                      : QuestStep::None;
    }
    if (host.quest == local->quest && host.objective_index >= 0 && local->objective_index >= 0 &&
        host.objective_index != local->objective_index)
    {
        return local->objective_index < host.objective_index ? QuestStep::FinishLocal : QuestStep::Ahead;
    }
    return host_done_here ? QuestStep::Ahead : QuestStep::FinishLocal;
}

bool QuestCatchUp::allow(const std::string& line, const std::string& host_objective, const std::string& local_objective)
{
    Track& t = m_lines[line];
    if (t.target != host_objective)
    {
        t = Track{host_objective, {}, 0};
    }
    if (t.last == local_objective || t.steps >= k_max_steps)
    {
        return false;
    }
    t.last = local_objective;
    ++t.steps;
    return true;
}

QuestVerdict judge_report(const QuestReportMsg& report, std::span<const QuestLine> lines)
{
    const auto it =
        std::find_if(lines.begin(), lines.end(), [&](const QuestLine& l) { return l.objective == report.objective; });
    if (it == lines.end())
    {
        return {};
    }
    if (it->max > 0)
    {
        const std::int32_t room = std::max(0, it->max - it->progress);
        const std::int32_t added = std::min(report.added, room);
        return added > 0 ? QuestVerdict{QuestVerdict::Kind::AddProgress, added} : QuestVerdict{};
    }
    return report.done ? QuestVerdict{QuestVerdict::Kind::Finish, 0} : QuestVerdict{};
}

void QuestProgressWatch::set_known(const std::string& objective, std::int32_t progress)
{
    m_known[objective] = progress;
}

std::optional<std::int32_t> QuestProgressWatch::observe(const std::string& objective, std::int32_t progress)
{
    const auto [it, first] = m_known.try_emplace(objective, progress);
    if (first || progress <= it->second)
    {
        it->second = progress;
        return std::nullopt;
    }
    const std::int32_t rise = progress - it->second;
    it->second = progress;
    m_awaiting.insert(objective);
    return rise;
}

bool QuestProgressWatch::awaiting(const std::string& objective) const
{
    return m_awaiting.contains(objective);
}

void QuestProgressWatch::reset()
{
    m_known.clear();
    m_awaiting.clear();
}

bool SequenceHold::hold(const std::string& objective, const State& state, double now)
{
    const double waited = now - m_since.try_emplace(objective, now).first->second;
    if (state.playing)
    {
        return waited < (state.length > 0 ? state.length : k_unknown_length) + k_margin;
    }
    return !state.has_player && waited < k_start_grace;
}

} // namespace gsscoop::core
