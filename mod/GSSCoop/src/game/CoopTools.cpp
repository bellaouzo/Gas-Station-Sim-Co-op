// CoopController's part for the Host tools tab and its test save restore.
#include "CoopController.h"
#include "game/engine/Log.h"
#include "platform/SaveBackups.h"
#include "platform/SaveGuard.h"

#include <format>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

constexpr double k_menu_timeout = 60.0;
constexpr double k_guard_timeout = 10.0;
constexpr double k_continue_timeout = 20.0;

} // namespace

void CoopController::attach_host_tools(HostToolsBridge& bridge)
{
    m_tools = std::make_unique<HostTools>(bridge, m_sync.building(), m_config.host_tools_backup);
}

void CoopController::tick_host_tools(double now)
{
    if (!m_tools)
    {
        return;
    }
    HostTools::Frame frame;
    frame.now = now;
    frame.client = m_session && m_session->role() == core::Role::Client;
    frame.in_world = !frame.client && !m_restore && in_game_world(now);
    if (frame.in_world)
    {
        frame.controller = m_local.controller(now);
        frame.pawn = m_local.pawn(now);
        frame.world = m_local.world(now);
        frame.puppets = &m_sync.puppets();
        if (m_session)
        {
            for (const auto& player : m_session->players())
            {
                if (!player.is_local)
                {
                    frame.players.push_back(player);
                }
            }
        }
    }
    m_tools->tick(frame);
    if (auto folder = m_tools->take_restore(); folder && !frame.client)
    {
        start_restore(*folder, now);
    }
    tick_restore(now);
}

void CoopController::end_restore(const std::string& text, double now, bool error)
{
    m_restore.reset();
    if (error)
    {
        log_error("tools", text);
    }
    else
    {
        log_info("tools", text);
    }
    m_tools->note(text);
    m_ui.toast(text, now, error ? core::ToastKind::Error : core::ToastKind::Info);
}

void CoopController::start_restore(const std::string& folder, double now)
{
    if (m_restore)
    {
        return;
    }
    const auto save_dir = platform::default_save_dir();
    if (save_dir.empty())
    {
        end_restore("Can't restore: the save folder isn't known", now, true);
        return;
    }
    const auto copy = platform::back_up_saves(save_dir, platform::today_text(), "before-restore");
    if (!copy.error.empty())
    {
        end_restore("Can't restore: " + copy.error, now, true);
        return;
    }
    log_info("tools", std::format("restoring {}; the current saves are in {}", folder, copy.path.filename().string()));
    m_tools->note("Current saves kept in " + copy.path.filename().string());
    if (m_world_join.busy())
    {
        m_world_join.cancel("restoring a test save");
    }
    if (m_session)
    {
        stop("restoring a test save", core::LeaveReason::Stopped);
    }
    m_restore = Restore{Restore::Stage::Copy, folder, now};
    if (!m_local.map_name(now).starts_with("Menu"))
    {
        m_restore->stage = Restore::Stage::ToMenu;
        if (!open_main_menu(m_local.world(now)))
        {
            end_restore("Can't restore: the main menu didn't open. Go there yourself and try again", now, true);
        }
    }
}

void CoopController::tick_restore(double now)
{
    if (!m_restore)
    {
        return;
    }
    auto& r = *m_restore;
    const bool on_menu = m_local.map_name(now).starts_with("Menu");
    switch (r.stage)
    {
    case Restore::Stage::ToMenu:
        if (on_menu)
        {
            r = Restore{Restore::Stage::Copy, r.folder, now};
        }
        else if (now - r.since > k_menu_timeout)
        {
            end_restore("Can't restore: the main menu never opened", now, true);
        }
        return;
    case Restore::Stage::Copy: {
        // A client's own saves are put back before the menu loads; copying before that would be undone.
        if (m_client_saves.guarding() && now - r.since < k_guard_timeout)
        {
            return;
        }
        const auto save_dir = platform::default_save_dir();
        if (const std::string why = platform::replace_saves(save_dir, save_dir.parent_path() / r.folder); !why.empty())
        {
            m_restore_at_quit = r.folder;
            end_restore(std::format("Couldn't put the test save in place ({}). It is copied when the game closes; "
                                    "start the game again then",
                                    why),
                        now, true);
            return;
        }
        log_info("tools", "copied " + r.folder + " over SaveGames");
        r = Restore{Restore::Stage::Continue, r.folder, now};
        return;
    }
    case Restore::Stage::Continue:
        if (on_menu && m_menu.continue_latest_save())
        {
            end_restore("Test save restored, loading it", now, false);
        }
        else if (now - r.since > k_continue_timeout)
        {
            end_restore("Test save restored. Press Continue to load it", now, false);
        }
        return;
    }
}

void CoopController::restore_at_quit()
{
    if (m_restore_at_quit.empty())
    {
        return;
    }
    const auto save_dir = platform::default_save_dir();
    const std::string why = platform::replace_saves(save_dir, save_dir.parent_path() / m_restore_at_quit);
    if (why.empty())
    {
        log_info("tools", "copied " + m_restore_at_quit + " over SaveGames while closing; it loads next time");
    }
    else
    {
        log_error("tools", "couldn't copy " + m_restore_at_quit + " while closing either: " + why);
    }
    m_restore_at_quit.clear();
}

} // namespace gsscoop::game
