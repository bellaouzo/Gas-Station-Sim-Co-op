#include "ClientSaves.h"

#include "Log.h"

#include <format>

namespace gsscoop::game
{

ClientSaves::ClientSaves(bool enabled) : m_enabled(enabled)
{
    const auto save_dir = platform::default_save_dir();
    if (save_dir.empty())
    {
        return;
    }
    m_guard.emplace(save_dir, save_dir.parent_path() / "GSSCoop");
    if (m_guard->armed())
    {
        log_info("saves", "your saves from an earlier co-op session are backed up; they go back before the next map loads");
    }
}

bool ClientSaves::before_join()
{
    if (!m_enabled)
    {
        return true;
    }
    if (!m_guard)
    {
        log_error("saves", "can't find your save folder (LOCALAPPDATA is not set), so not joining. "
                           "Set ProtectClientSaves=0 in GSSCoop.ini to join anyway.");
        return false;
    }
    const auto result = m_guard->arm();
    if (!result.ok)
    {
        log_error("saves", "could not back up your saves, so not joining: " + result.error);
        return false;
    }
    if (result.files > 0)
    {
        log_info("saves", std::format("backed up {} save files; they go back when you leave", result.files));
    }
    return true;
}

void ClientSaves::after_leave()
{
    if (!m_guard || !m_guard->armed())
    {
        return;
    }
    restore("on leaving");
    if (m_guard->arm().ok)
    {
        log_info("saves", "anything the game saves before you return to the menu or load a save is set aside");
    }
}

void ClientSaves::before_map_load()
{
    restore("before the map loads");
}

void ClientSaves::restore(std::string_view when)
{
    if (!m_guard || !m_guard->armed() || m_guard->held_by_other_instance())
    {
        return;
    }
    const auto result = m_guard->restore();
    if (!result.ok)
    {
        log_error("saves", std::format("could not put your saves back {} ({}); trying again at the next map load",
                                       when, result.error));
        return;
    }
    log_info("saves", std::format("your own saves are back {} ({} files put back)", when, result.files));
    if (result.set_aside > 0)
    {
        log_info("saves", std::format("{} saves written during co-op were moved to {}", result.set_aside,
                                      m_guard->set_aside_root().string()));
    }
}

} // namespace gsscoop::game
