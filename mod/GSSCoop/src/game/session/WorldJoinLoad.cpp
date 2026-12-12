// WorldJoin: loading the host's save once it is here, directly or through the main menu's Continue.
#include "ClientSaves.h"
#include "game/engine/Log.h"
#include "game/ui/MainMenuButtons.h"
#include "IntroWatch.h"
#include "SaveLoad.h"
#include "WorldJoin.h"

#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

// F9 opens the level 3 s after InitLoadGame, behind the loading screen; 1 s is enough for it to show.
constexpr double k_open_delay = 1.0;
constexpr double k_direct_timeout = 15.0;   // OpenLevel ran but no map load followed
constexpr double k_menu_timeout = 60.0;     // leaving the world for the main menu
constexpr double k_continue_timeout = 20.0; // the menu enables Continue about 2 s after it opens
constexpr double k_continue_retry = 10.0;   // Continue ran but the menu is still up
constexpr const char* k_default_level = "DemoMapka";

bool is_menu(std::string_view map)
{
    return map.starts_with("Menu");
}

} // namespace

void WorldJoin::tick_direct(double now, std::string_view map, RC::Unreal::UObject* context)
{
    if (m_intro.running())
    {
        return; // the player's own intro ends first
    }
    if (!m_written)
    {
        const auto slot = m_saves.write_host_world(m_data, m_file);
        if (!slot)
        {
            fail("could not write the host's save (see the log)", now);
            return;
        }
        m_slot = *slot;
        m_written = true;
    }
    if (!m_load_called)
    {
        m_load_called = true;
        if (!begin_save_load(m_slot))
        {
            fall_back("the game's load call is missing", now, map);
            return;
        }
        const auto loading = game_instance_loading();
        log_info("world", std::format("loading the host's world from slot {} (game loading flag: {})", m_slot,
                                      loading ? (*loading ? "set" : "not set") : "unreadable"));
        m_deadline = now + k_open_delay;
        return;
    }
    if (!m_opened)
    {
        if (now < m_deadline)
        {
            return;
        }
        m_opened = true;
        const std::string level = m_level.empty() ? std::string(k_default_level) : m_level;
        if (!open_level(context, level))
        {
            fall_back("could not open " + level, now, map);
            return;
        }
        log_info("world", "opening " + level);
        m_deadline = now + k_direct_timeout;
        return;
    }
    if (now > m_deadline)
    {
        fall_back("the level never started loading", now, map);
    }
}

void WorldJoin::fall_back(std::string_view why, double now, std::string_view map)
{
    log_warn("world", std::format("could not load the host's world directly: {}", why));
    m_saves.cancel_host_world();
    m_written = m_load_called = m_opened = m_load_started = false;
    if (std::exchange(m_fell_back, true))
    {
        fail(why, now);
        return;
    }
    if (!m_saves.has_save_to_join())
    {
        fail(std::format("{}, and without a save of your own the menu's Continue can't load it instead", why), now);
        return;
    }
    log_info("world", "loading it through the main menu's Continue instead");
    m_menu_requested = false;
    m_stage = is_menu(map) ? Stage::Continue : Stage::ToMenu;
    m_deadline = now + (is_menu(map) ? k_continue_timeout : k_menu_timeout);
}

void WorldJoin::tick_to_menu(double now, std::string_view map, RC::Unreal::UObject* context)
{
    if (is_menu(map))
    {
        m_stage = Stage::Continue;
        m_deadline = now + k_continue_timeout;
        return;
    }
    if (!m_menu_requested)
    {
        m_menu_requested = true;
        log_info("world", "going to the main menu to load the host's world");
        if (!open_main_menu(context))
        {
            fail("could not open the main menu", now);
        }
        return;
    }
    if (now > m_deadline)
    {
        fail("the main menu never opened", now);
    }
}

void WorldJoin::tick_continue(double now)
{
    if (!m_written)
    {
        if (!m_saves.write_host_world(m_data, m_file))
        {
            fail("could not write the host's save (see the log)", now);
            return;
        }
        m_written = true;
        m_data = core::Bytes();
    }
    if (m_menu.continue_latest_save())
    {
        log_info("world", "loading the host's world with Continue");
        m_stage = Stage::Loading;
        m_continue_at = now;
        return;
    }
    if (now > m_deadline)
    {
        fail("the menu's Continue never became available", now);
    }
}

void WorldJoin::tick_loading(double now, std::string_view map, bool in_world)
{
    if (in_world && m_intro.running())
    {
        // The level came up as a new game: the save was not applied.
        fall_back("the game started a new game instead of loading the host's save", now, map);
        return;
    }
    if (in_world)
    {
        log_info("world", "the host's world is loaded; joining");
        m_stage = Stage::Ready;
    }
    else if (!m_load_started && is_menu(map) && now - m_continue_at > k_continue_retry)
    {
        m_stage = Stage::Continue;
        m_deadline = now + k_continue_timeout;
    }
}

void WorldJoin::on_load_map(std::string_view map)
{
    const bool loading_stage = m_stage == Stage::DirectLoad || m_stage == Stage::Continue || m_stage == Stage::Loading;
    if (!m_written || !loading_stage)
    {
        return;
    }
    if (is_menu(map))
    {
        if (m_load_started)
        {
            // The player left the host's world before the join finished. The saves go back with this load.
            log_info("world", "went back to the main menu while the host's world was loading; join stopped");
            reset();
        }
        return;
    }
    if (m_stage == Stage::Continue)
    {
        log_info("world", "the game started loading a save before the mod pressed Continue; it holds the host's "
                          "world, so the join goes on");
    }
    m_stage = Stage::Loading;
    m_load_started = true;
    m_data = core::Bytes();
}

} // namespace gsscoop::game
