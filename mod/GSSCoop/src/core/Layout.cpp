#include "Layout.h"

#include <algorithm>
#include <format>

namespace gsscoop::core
{

std::string size_problem(std::string_view owner, std::string_view name, std::size_t want,
                         std::optional<std::size_t> found)
{
    if (!found)
    {
        return std::format("{} has no {}", owner, name);
    }
    if (*found != want)
    {
        return std::format("{}.{} is {} bytes, expected {}", owner, name, *found, want);
    }
    return {};
}

std::string stride_problem(std::string_view owner, std::string_view name, std::size_t want, std::size_t found)
{
    if (found != want)
    {
        return std::format("{}.{} entries are 0x{:X} bytes, expected 0x{:X}", owner, name, found, want);
    }
    return {};
}

std::string field_problem(std::string_view entry, std::string_view name, FieldLayout want,
                          std::optional<FieldLayout> found)
{
    if (!found)
    {
        return std::format("{} has no {}", entry, name);
    }
    if (found->offset != want.offset || found->size != want.size)
    {
        return std::format("{}.{} is at 0x{:X} with {} bytes, expected 0x{:X} with {}", entry, name, found->offset,
                           found->size, want.offset, want.size);
    }
    return {};
}

void LayoutReport::add(std::string problem)
{
    if (!problem.empty() && std::find(m_problems.begin(), m_problems.end(), problem) == m_problems.end())
    {
        m_problems.push_back(std::move(problem));
    }
}

std::string LayoutReport::line() const
{
    std::string out = m_feature + " is off, the game's layout changed:";
    for (std::size_t i = 0; i < m_problems.size(); ++i)
    {
        out += (i ? "; " : " ") + m_problems[i];
    }
    return out;
}

} // namespace gsscoop::core
