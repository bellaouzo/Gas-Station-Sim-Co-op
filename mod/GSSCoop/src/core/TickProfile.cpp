#include "TickProfile.h"

#include <algorithm>
#include <format>

namespace gsscoop::core
{
namespace
{

double ms(double seconds)
{
    return seconds * 1000.0;
}

} // namespace

TickProfile::Part TickProfile::add_part(std::string name)
{
    m_rows.push_back(Row{std::move(name)});
    return m_rows.size() - 1;
}

void TickProfile::add(Part part, double seconds)
{
    if (part < m_rows.size() && seconds > 0.0)
    {
        m_rows[part].frame += seconds;
    }
}

void TickProfile::note(Part part, std::string detail)
{
    if (part < m_rows.size())
    {
        m_rows[part].detail = std::move(detail);
    }
}

std::string TickProfile::top_parts() const
{
    std::vector<const Row*> rows;
    for (const Row& row : m_rows)
    {
        if (row.frame > 0.0)
        {
            rows.push_back(&row);
        }
    }
    const std::size_t shown = std::min(rows.size(), k_parts_shown);
    std::partial_sort(rows.begin(), rows.begin() + static_cast<std::ptrdiff_t>(shown), rows.end(),
                      [](const Row* a, const Row* b) { return a->frame > b->frame; });
    std::string out;
    for (std::size_t i = 0; i < shown; ++i)
    {
        // A part under a tenth of a millisecond says nothing about a slow frame.
        if (i > 0 && rows[i]->frame < 0.0001)
        {
            break;
        }
        out += std::format("{}{:.1f} in {}", i == 0 ? "" : ", ", ms(rows[i]->frame), rows[i]->name);
        if (!rows[i]->detail.empty())
        {
            out += " (" + rows[i]->detail + ")";
        }
    }
    return out;
}

std::optional<std::string> TickProfile::end_frame(double now)
{
    double frame = 0.0;
    for (Row& row : m_rows)
    {
        frame += row.frame;
        row.total += row.frame;
        row.worst = std::max(row.worst, row.frame);
    }
    ++m_frames;
    m_total += frame;
    m_worst = std::max(m_worst, frame);
    if (frame >= k_slow_frame)
    {
        ++m_slow;
        ++m_slow_unreported;
        if (frame > m_worst_unreported)
        {
            m_worst_unreported = frame;
            m_worst_parts = top_parts();
        }
    }
    for (Row& row : m_rows)
    {
        row.frame = 0.0;
        row.detail.clear();
    }
    if (m_slow_unreported == 0 || now < m_next_report)
    {
        return std::nullopt;
    }
    std::string line = std::format("{} frame(s) spent {:.0f} ms or more in the mod; the worst {:.1f} ms, {}",
                                   m_slow_unreported, ms(k_slow_frame), ms(m_worst_unreported), m_worst_parts);
    m_slow_unreported = 0;
    m_worst_unreported = 0.0;
    m_next_report = now + k_report_interval;
    return line;
}

std::vector<std::string> TickProfile::lines(std::size_t most) const
{
    std::vector<std::string> out;
    if (m_frames == 0)
    {
        return out;
    }
    out.push_back(std::format("frame time: {} frames, average {:.3f} ms, worst {:.2f} ms, {} of {:.0f} ms or more",
                              m_frames, ms(m_total) / static_cast<double>(m_frames), ms(m_worst), m_slow,
                              ms(k_slow_frame)));
    std::vector<const Row*> rows;
    for (const Row& row : m_rows)
    {
        if (row.total > 0.0)
        {
            rows.push_back(&row);
        }
    }
    std::sort(rows.begin(), rows.end(), [](const Row* a, const Row* b) { return a->total > b->total; });
    rows.resize(std::min(rows.size(), most));
    for (const Row* row : rows)
    {
        out.push_back(std::format("frame time {}: average {:.3f} ms, worst {:.2f} ms", row->name,
                                  ms(row->total) / static_cast<double>(m_frames), ms(row->worst)));
    }
    return out;
}

void TickProfile::reset()
{
    for (Row& row : m_rows)
    {
        row.total = row.worst = row.frame = 0.0;
        row.detail.clear();
    }
    m_frames = m_slow = m_slow_unreported = 0;
    m_total = m_worst = m_worst_unreported = m_next_report = 0.0;
    m_worst_parts.clear();
}

} // namespace gsscoop::core
