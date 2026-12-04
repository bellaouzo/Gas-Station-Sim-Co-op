#include "Pins.h"

#include <algorithm>

namespace gsscoop::core
{

Pins Pins::from_text(std::string_view text)
{
    Pins pins;
    while (!text.empty())
    {
        const auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
        {
            line.remove_suffix(1);
        }
        if (!line.empty() && !pins.has(line))
        {
            pins.m_ids.emplace_back(line);
        }
    }
    return pins;
}

std::string Pins::to_text() const
{
    std::string out;
    for (const auto& id : m_ids)
    {
        out += id;
        out += '\n';
    }
    return out;
}

bool Pins::has(std::string_view id) const
{
    return std::find(m_ids.begin(), m_ids.end(), id) != m_ids.end();
}

void Pins::toggle(const std::string& id)
{
    if (const auto it = std::find(m_ids.begin(), m_ids.end(), id); it != m_ids.end())
    {
        m_ids.erase(it);
        return;
    }
    m_ids.push_back(id);
}

} // namespace gsscoop::core
