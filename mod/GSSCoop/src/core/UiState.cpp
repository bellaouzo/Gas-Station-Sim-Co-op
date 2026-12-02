#include "UiState.h"

#include <algorithm>
#include <cstddef>
#include <format>

namespace gsscoop::core
{
namespace
{

const char* kind_name(UiState::TransportKind kind)
{
    return kind == UiState::TransportKind::Steam ? "Steam" : "ENet";
}

std::string with_detail(std::string line, std::string_view detail)
{
    if (!detail.empty())
    {
        line += ' ';
        line += detail;
    }
    return line;
}

} // namespace

void UiState::set_status(Mode mode, TransportKind kind, int players, std::string_view detail)
{
    m_mode = mode;
    m_kind = kind;
    m_player_count = std::max(players, 0);
    m_detail = detail;
}

std::string UiState::status_line() const
{
    const char* noun = m_player_count == 1 ? "player" : "players";
    switch (m_mode)
    {
    case Mode::Off:
        return "Co-op: off";
    case Mode::Hosting:
    {
        std::string line = std::format("Co-op: hosting, {} {} ({})", m_player_count, noun, kind_name(m_kind));
        return m_detail.empty() ? line : line + ", " + m_detail;
    }
    case Mode::Joining:
        return with_detail("Co-op: joining", m_detail);
    case Mode::Connected:
        return std::format("Co-op: connected, {} {} ({})", m_player_count, noun, kind_name(m_kind));
    case Mode::Ended:
        return m_detail.empty() ? "Co-op: ended" : std::format("Co-op: ended, {}", m_detail);
    }
    return "Co-op: off";
}

void UiState::toast(std::string text, double now)
{
    std::erase_if(m_toasts, [&](const Toast& t) { return now - t.shown_at >= k_toast_seconds || t.text == text; });
    m_toasts.push_back(Toast{std::move(text), now});
    if (m_toasts.size() > k_max_toasts)
    {
        m_toasts.erase(m_toasts.begin(), m_toasts.end() - static_cast<std::ptrdiff_t>(k_max_toasts));
    }
}

std::vector<std::string> UiState::visible_toasts(double now) const
{
    std::vector<std::string> out;
    for (const auto& t : m_toasts)
    {
        if (now - t.shown_at < k_toast_seconds)
        {
            out.push_back(t.text);
        }
    }
    return out;
}

} // namespace gsscoop::core
