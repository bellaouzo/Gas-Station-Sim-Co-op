#include "HookTable.h"

#include <algorithm>

namespace gsscoop::core
{

std::optional<HookPath> parse_hook_path(std::string_view path)
{
    // Split on the last ':' because Blueprint function names can contain spaces ("Task Result").
    const auto colon = path.rfind(':');
    if (path.size() < 4 || path.front() != '/' || colon == std::string_view::npos || colon == 0 ||
        colon + 1 >= path.size())
    {
        return std::nullopt;
    }
    const auto owner = path.substr(0, colon);
    if (owner.find('.') == std::string_view::npos)
    {
        return std::nullopt;
    }
    return HookPath{std::string(owner), std::string(path.substr(colon + 1))};
}

HookId HookTable::add(std::string path, std::string system)
{
    m_hooks.push_back(Hook{std::move(path), std::move(system)});
    return static_cast<HookId>(m_hooks.size() - 1);
}

std::size_t HookTable::count(HookState state) const
{
    return static_cast<std::size_t>(
        std::count_if(m_hooks.begin(), m_hooks.end(), [state](const Hook& h) { return h.state == state; }));
}

std::vector<HookId> HookTable::due(double now) const
{
    std::vector<HookId> out;
    for (std::size_t i = 0; i < m_hooks.size(); ++i)
    {
        if (m_hooks[i].state == HookState::Pending && now >= m_hooks[i].next_try)
        {
            out.push_back(static_cast<HookId>(i));
        }
    }
    return out;
}

void HookTable::resolved(HookId id)
{
    m_hooks.at(id).state = HookState::Active;
}

bool HookTable::missing(HookId id, double now)
{
    Hook& h = m_hooks.at(id);
    h.state = HookState::Pending;
    h.next_try = now + m_retry_seconds;
    const bool first = !h.missing_logged;
    h.missing_logged = true;
    return first;
}

bool HookTable::unsupported(HookId id)
{
    Hook& h = m_hooks.at(id);
    h.state = HookState::Unsupported;
    const bool first = !h.unsupported_logged;
    h.unsupported_logged = true;
    return first;
}

void HookTable::lost(HookId id, double now)
{
    Hook& h = m_hooks.at(id);
    h.state = HookState::Pending;
    h.next_try = now;
    h.missing_logged = false;
}

} // namespace gsscoop::core
