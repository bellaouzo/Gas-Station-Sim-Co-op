// CoopController's part for the Host tools tab and its test save restore.
#include "CoopController.h"
#include "core/protocol/SessionMessages.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/session/SaveSlotList.h"
#include "platform/SaveBackups.h"
#include "platform/SaveGuard.h"

#include <cstdint>
#include <filesystem>
#include <format>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

constexpr double k_menu_timeout = 60.0;
constexpr double k_guard_timeout = 10.0;
constexpr double k_continue_timeout = 20.0;
constexpr double k_quit_delay = 4.0; // long enough to read the toast

bool quit_game(RC::Unreal::UObject* context)
{
    auto* kismet = RC::Unreal::UObjectGlobals::StaticFindObject<RC::Unreal::UObject*>(
        nullptr, nullptr, STR("/Script/Engine.Default__KismetSystemLibrary"));
    if (!kismet || !context)
    {
        return false;
    }
    FunctionCall quit(kismet, STR("QuitGame"));
    quit.set("WorldContextObject", context);
    quit.set<std::uint8_t>("QuitPreference", 0); // EQuitPreference::Quit
    return quit.invoke();
}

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
        after_restore_copy(now);
        return;
    }
    case Restore::Stage::Continue:
        if (on_menu && m_menu.continue_latest_save())
        {
            const std::string loaded = m_save_share.loaded_slot();
            if (loaded == r.slot)
            {
                end_restore("Test save restored, loading " + r.slot, now, false);
            }
            else
            {
                end_restore(std::format("Continue loaded {}, not the restored {}. Close the game and use Continue "
                                        "after starting it again",
                                        loaded.empty() ? std::string("nothing") : loaded, r.slot),
                            now, true);
            }
        }
        else if (now - r.since > k_continue_timeout)
        {
            end_restore("Test save restored. Press Continue to load " + r.slot, now, false);
        }
        return;
    case Restore::Stage::Quit:
        if (now - r.since > k_quit_delay)
        {
            m_restore.reset();
            if (!quit_game(m_local.world(now)))
            {
                log_error("tools", "couldn't close the game; close it yourself before loading a save");
            }
        }
        return;
    }
}

void CoopController::after_restore_copy(double now)
{
    auto& r = *m_restore;
    const auto save_dir = platform::default_save_dir();
    // Until the list is read again the game still lists the old saves: Continue would ask for a file that
    // is gone, and the next save would write the old list over the restored SaveSlots.sav.
    if (!reload_slot_list())
    {
        log_error("tools", "couldn't read the restored SaveSlots.sav into the game; closing it so the next start "
                           "reads it");
        r = Restore{Restore::Stage::Quit, r.folder, now};
        m_ui.toast("Test save copied. Closing the game: start it again and press Continue", now,
                   core::ToastKind::Error);
        return;
    }
    const auto rows = read_slot_list();
    const auto pick = platform::pick_restored_slot(save_dir, rows);
    const std::string next = continue_slot();
    log_info("tools", std::format("reloaded the save list ({} slots); Continue now picks {}", rows.size(),
                                  next.empty() ? std::string("nothing") : next));
    if (!pick)
    {
        end_restore("Test save restored, but it has no world save to load", now, true);
        return;
    }
    log_info("tools", std::format("expected slot {} ({})", pick->name, pick->why));
    std::error_code ec;
    if (next.empty() || !std::filesystem::is_regular_file(save_dir / (next + ".sav"), ec))
    {
        log_error("tools", "Continue would load a save that isn't on disk; closing the game so the next start "
                           "reads the restored list");
        r = Restore{Restore::Stage::Quit, r.folder, now};
        m_ui.toast("Test save copied. Closing the game: start it again and press Continue", now,
                   core::ToastKind::Error);
        return;
    }
    if (next != pick->name)
    {
        log_warn("tools", "Continue picks a different slot than the newest in the list; loading Continue's");
    }
    log_info("tools", "loading slot " + next + " through the menu's Continue");
    r = Restore{Restore::Stage::Continue, r.folder, now, next};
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
