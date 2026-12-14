#include "UpdateStatus.h"

#include "core/Version.h"

#include <cmath>
#include <format>

namespace gsscoop::core
{

std::string update_menu_text(const UpdateStatus& s)
{
    using Phase = UpdateStatus::Phase;
    switch (s.phase)
    {
    case Phase::Available:
        if (!s.problem.empty())
        {
            return std::format("GSSCoop {} is out, but {}. Get it from the release page.", s.latest, s.problem);
        }
        return std::format("GSSCoop {} is out (you have {}).", s.latest, s.current);
    case Phase::Downloading:
        if (s.progress)
        {
            const int percent = static_cast<int>(std::lround(*s.progress * 100.0f));
            return std::format("Downloading GSSCoop {}: {}%", s.latest, percent);
        }
        return std::format("Downloading GSSCoop {}", s.latest);
    case Phase::Installing:
        return std::format("Installing GSSCoop {}", s.latest);
    case Phase::Installed:
        return std::format("GSSCoop {} is installed. Restart the game to finish the update.", s.latest);
    case Phase::Failed:
        return std::format("The update to GSSCoop {} failed: {}.", s.latest, s.detail);
    case Phase::Off:
    case Phase::Checking:
    case Phase::UpToDate:
    case Phase::CheckFailed:
        break;
    }
    return {};
}

std::string update_button_text(const UpdateStatus& s)
{
    if (!s.can_install())
    {
        return {};
    }
    return s.phase == UpdateStatus::Phase::Failed ? "Try the update again" : "Update GSSCoop to " + s.latest;
}

std::string update_panel_text(const UpdateStatus& s)
{
    using Phase = UpdateStatus::Phase;
    switch (s.phase)
    {
    case Phase::Off:
        return "Update check is off (AutoUpdate in GSSCoop.ini).";
    case Phase::Checking:
        return "Looking for a newer GSSCoop";
    case Phase::UpToDate:
        return "GSSCoop is up to date.";
    case Phase::CheckFailed:
        return "Could not look for updates: " + s.detail;
    case Phase::Installed:
        return update_menu_text(s) + " The old files are in " + s.detail;
    default:
        return update_menu_text(s);
    }
}

std::string version_label(const UpdateStatus& s)
{
    return s.release_build ? s.current : s.current + " (dev build)";
}

std::string version_line(const UpdateStatus& s, bool with_update)
{
    using Phase = UpdateStatus::Phase;
    std::string line = "GSSCoop " + (s.current.empty() ? std::string(k_mod_version) : version_label(s));
    if (!with_update)
    {
        return line;
    }
    switch (s.phase)
    {
    case Phase::Available:
    case Phase::Failed:
        return line + ", update available";
    case Phase::Downloading:
    case Phase::Installing:
        return line + ", updating";
    case Phase::Installed:
        return line + ", restart to update";
    default:
        return line;
    }
}

bool update_text_is_warning(const UpdateStatus& s)
{
    using Phase = UpdateStatus::Phase;
    return s.phase == Phase::Failed || s.phase == Phase::CheckFailed ||
           (s.phase == Phase::Available && !s.problem.empty());
}

} // namespace gsscoop::core
