#include "QuestSync.h"

#include <algorithm>
#include <tuple>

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

QuestStep plan_line(const QuestLine& host, const QuestLine* local)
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
    const bool ordered =
        host.quest_index >= 0 && host.objective_index >= 0 && local->quest_index >= 0 && local->objective_index >= 0;
    if (!ordered)
    {
        return QuestStep::Unknown;
    }
    const auto here = std::tuple{local->quest_index, local->objective_index};
    const auto there = std::tuple{host.quest_index, host.objective_index};
    if (here < there)
    {
        return QuestStep::FinishLocal;
    }
    return here > there ? QuestStep::Ahead : QuestStep::Unknown;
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

} // namespace gsscoop::core
