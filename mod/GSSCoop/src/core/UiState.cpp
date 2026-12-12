#include "UiState.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace gsscoop::core
{
namespace
{

std::string player_count(int players)
{
    return std::format("{} {}", players, players == 1 ? "player" : "players");
}

int percent(float progress)
{
    return static_cast<int>(std::floor(std::clamp(progress, 0.f, 1.f) * 100.f));
}

std::string download_size(std::uint32_t received, std::uint32_t total)
{
    constexpr double k_mb = 1024.0 * 1024.0;
    if (total >= k_mb)
    {
        return std::format("{:.1f} of {:.1f} MB", received / k_mb, total / k_mb);
    }
    return std::format("{} of {} KB", (received + 1023) / 1024, (total + 1023) / 1024);
}

std::string menu_join_text(const UiState::Status& s)
{
    using Stage = UiState::JoinStage;
    switch (s.stage)
    {
    case Stage::FindingRoom:
        return s.target.empty() ? "Looking for the host's game..." : "Looking for " + s.target + "...";
    case Stage::Connecting:
        return "Connecting to the host...";
    case Stage::AskingWorld:
        return "Connected. Waiting for the host's world...";
    case Stage::Downloading: {
        std::string line = std::format("Downloading the host's world: {}%", percent(s.progress.value_or(0.f)));
        return s.total ? line + " (" + download_size(s.received, s.total) + ")" : line;
    }
    case Stage::Loading:
        return "Loading the host's world...";
    case Stage::HostIntro:
        return s.wait_seconds > 0
                   ? std::format("The host is watching the intro. Their world follows in about {} s...", s.wait_seconds)
                   : std::string("The host is watching the intro. Their world follows when it ends...");
    case Stage::OwnIntro:
        return "Starting a new game: you watch the intro too, then load the host's world...";
    }
    return "Joining...";
}

} // namespace

double UiState::toast_seconds(ToastKind kind)
{
    switch (kind)
    {
    case ToastKind::Warning:
        return 6.0;
    case ToastKind::Error:
        return 8.0;
    default:
        return 5.0;
    }
}

std::string UiState::status_line() const
{
    const Status& s = m_status;
    const char* kind = s.kind == TransportKind::Steam ? "Steam" : "ENet";
    switch (s.mode)
    {
    case Mode::Off:
        return "Co-op: off";
    case Mode::Hosting: {
        std::string line = std::format("Co-op: hosting, {} ({})", player_count(s.players), kind);
        return s.room_code.empty() ? line : line + ", room code " + s.room_code;
    }
    case Mode::Joining: {
        std::string line = s.target.empty() ? "Co-op: joining" : "Co-op: joining " + s.target;
        switch (s.stage)
        {
        case JoinStage::FindingRoom:
            return line + ", looking for the game";
        case JoinStage::Connecting:
            return line;
        case JoinStage::AskingWorld:
            return line + ", asking the host for its world";
        case JoinStage::Downloading:
            return line + std::format(", downloading the host's world {}%", percent(s.progress.value_or(0.f)));
        case JoinStage::Loading:
            return line + ", loading the host's world";
        case JoinStage::HostIntro:
            return line + ", the host is watching the intro";
        case JoinStage::OwnIntro:
            return line + " after your intro";
        }
        return line;
    }
    case Mode::Connected:
        return std::format("Co-op: connected, {} ({})", player_count(s.players), kind);
    case Mode::Ended:
        return s.reason.empty() ? "Co-op: ended" : "Co-op: ended, " + s.reason;
    }
    return "Co-op: off";
}

UiState::StatusView UiState::status_view() const
{
    const Status& s = m_status;
    StatusView v;
    v.mode = s.mode;
    const std::string transport = s.kind == TransportKind::Steam ? "Steam" : "Direct";
    switch (s.mode)
    {
    case Mode::Off:
        break;
    case Mode::Hosting:
        v = {s.mode, "Hosting", player_count(s.players), transport, std::nullopt, false, s.room_code};
        break;
    case Mode::Connected:
        v = {s.mode, "Connected", player_count(s.players), transport};
        break;
    case Mode::Joining:
        v.primary = "Joining";
        v.secondary = s.target;
        switch (s.stage)
        {
        case JoinStage::FindingRoom:
            v.tertiary = "Looking for the game";
            break;
        case JoinStage::Connecting:
            v.tertiary = "Connecting";
            break;
        case JoinStage::AskingWorld:
            v.tertiary = "Asking for the world";
            break;
        case JoinStage::Downloading:
            v.tertiary = "Downloading world";
            v.progress = s.progress;
            break;
        case JoinStage::Loading:
            v.tertiary = "Loading world";
            break;
        case JoinStage::HostIntro:
            v.tertiary = "Host is watching the intro";
            break;
        case JoinStage::OwnIntro:
            v.tertiary = "After your intro";
            break;
        }
        v.busy = !v.progress;
        break;
    case Mode::Ended:
        v.primary = "Session ended";
        v.secondary = s.reason.empty() ? "Could not reach the host" : s.reason;
        break;
    }
    return v;
}

UiState::MenuLine UiState::menu_line(double now) const
{
    if (m_status.mode == Mode::Joining)
    {
        const bool fetching = m_status.stage != JoinStage::FindingRoom && m_status.stage != JoinStage::Loading &&
                              m_status.stage != JoinStage::OwnIntro;
        return MenuLine{menu_join_text(m_status), ToastKind::Info, true, fetching};
    }
    if (m_status.mode == Mode::Ended && !m_status.reason.empty())
    {
        return MenuLine{m_status.reason, ToastKind::Warning};
    }
    if (m_toasts.empty())
    {
        return {};
    }
    const Toast& t = m_toasts.back();
    const bool problem = t.kind == ToastKind::Warning || t.kind == ToastKind::Error;
    const double until = problem ? t.shown_at + k_menu_problem_seconds : t.expires_at;
    if (now >= until)
    {
        return {};
    }
    return MenuLine{t.text, t.kind};
}

void UiState::toast(std::string text, double now, ToastKind kind)
{
    std::erase_if(m_toasts, [&](const Toast& t) { return now >= t.expires_at || t.text == text; });
    const double expires = now + toast_seconds(kind);
    m_toasts.push_back(Toast{std::move(text), kind, now, expires, k_fade_out, false});
    auto staying = std::count_if(m_toasts.begin(), m_toasts.end(), [](const Toast& t) { return !t.leaving; });
    for (auto& t : m_toasts)
    {
        if (staying <= static_cast<std::ptrdiff_t>(k_max_toasts))
        {
            break;
        }
        if (!t.leaving)
        {
            t.leaving = true;
            t.fade_out = std::min(k_cut_fade, t.expires_at - now);
            t.expires_at = now + t.fade_out;
            --staying;
        }
    }
}

std::vector<ToastView> UiState::visible_toasts(double now) const
{
    std::vector<ToastView> out;
    for (const auto& t : m_toasts)
    {
        if (now < t.expires_at)
        {
            out.push_back(ToastView{t.text, t.kind, now - t.shown_at, t.expires_at - t.shown_at, t.fade_out});
        }
    }
    return out;
}

std::vector<std::string> UiState::toast_texts(double now) const
{
    std::vector<std::string> out;
    for (const auto& t : visible_toasts(now))
    {
        out.push_back(t.text);
    }
    return out;
}

} // namespace gsscoop::core
