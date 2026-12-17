#include "common/Ini.h"
#include "common/Platform.h"
#include "CoopController.h"
#include "game/engine/Log.h"

#include <format>
#include <string_view>
#include <utility>

namespace gsscoop::game
{

void CoopController::handle_menu(double now)
{
    if (m_session)
    {
        return;
    }
    if (in_game_world(now))
    {
        if (std::exchange(m_pending_host, false))
        {
            const bool by_code = std::exchange(m_pending_host_code, false);
            m_invite_when_hosting = !by_code && !std::exchange(m_auto_hosting, false);
            start(core::Role::Host, now, by_code);
        }
        else if (std::exchange(m_pending_join, false))
        {
            if (m_rejoin.active())
            {
                start_join(rejoin_target(), now);
            }
            else
            {
                start_client(0, now);
            }
        }
        return;
    }
    if (!m_local.map_name(now).starts_with("Menu"))
    {
        return;
    }
    const auto choice = m_menu.tick(now);
    const bool map_picked = m_menu.take_map_picked();
    if (choice.click == MainMenuButtons::Click::Cancel)
    {
        m_world_join.cancel("cancelled from the menu");
        stop_rejoining("cancelled from the menu", now);
        m_ui.toast("Join cancelled", now);
        return;
    }
    if (m_world_join.busy())
    {
        return; // the menu stays attached for its Continue; clicks wait
    }
    if (m_auto != AutoStart::Off)
    {
        handle_auto_start(now);
        return;
    }
    if (map_picked && std::exchange(m_host_new_game, false) && start_new_world())
    {
        log_info("session", "a new game is starting; hosting it as soon as the world is up, intro and all");
        m_pending_host = true;
        m_pending_host_code = false;
    }
    // Without LoadHostStation an invite accepted here loads the latest save, then handle_lobby joins.
    // If the save never starts loading (still on the menu), Continue runs again after a while.
    constexpr double k_continue_retry = 10.0;
    const bool may_continue = m_invite_continue_at == 0 || now - m_invite_continue_at > k_continue_retry;
    if (!m_config.load_host_world && m_pending_lobby && may_continue)
    {
        if (!has_save_to_join(now))
        {
            m_pending_lobby.reset();
            return;
        }
        if (m_menu.continue_latest_save())
        {
            log_info("steam", "loading your latest save to join the invite");
            m_invite_continue_at = now;
            return;
        }
    }
    switch (choice.click)
    {
    case MainMenuButtons::Click::HostLatest:
        m_pending_host = m_menu.continue_latest_save();
        m_pending_host_code = false;
        break;
    case MainMenuButtons::Click::OpenWorlds:
    case MainMenuButtons::Click::HostWorld:
    case MainMenuButtons::Click::HostWorldCode:
    case MainMenuButtons::Click::NewWorld:
    case MainMenuButtons::Click::WantSaves:
    case MainMenuButtons::Click::ImportSave:
    case MainMenuButtons::Click::RenameWorld:
    case MainMenuButtons::Click::DeleteWorld:
        handle_world_choice(choice, now);
        break;
    case MainMenuButtons::Click::JoinFriend:
        handle_join_click(now);
        break;
    case MainMenuButtons::Click::JoinCode:
        join_by_code(choice.code, now);
        break;
    case MainMenuButtons::Click::Update:
        install_update();
        break;
    case MainMenuButtons::Click::None:
    case MainMenuButtons::Click::Cancel:
        break;
    }
}

void CoopController::handle_join_click(double now)
{
    stop_rejoining("joining again by hand", now);
    if (m_lobby_wait || !has_save_to_join(now) || m_pending_lobby || find_hosting_friend(now))
    {
        return; // a pending invite is picked up by handle_lobby
    }
    if (m_net.steam_available())
    {
        log_info("steam", "no friend is hosting a co-op game; opening the friends list");
        m_net.invite(); // no lobby yet, so this opens the friends list
        return;
    }
    if (m_config.load_host_world)
    {
        start_client(0, now); // ENet to HostAddress: fetch the host's world from here
        return;
    }
    m_pending_join = true;
    m_menu.continue_latest_save();
}

void CoopController::read_auto_start()
{
    const std::string value = platform::env_var("GSSCOOP_AUTO");
    if (value.empty())
    {
        return;
    }
    const std::string_view text = value;
    const auto colon = text.find(':');
    const std::string_view mode = text.substr(0, colon);
    if (platform::same_text(mode, "host") && colon == std::string_view::npos)
    {
        m_auto = AutoStart::Host;
    }
    else if (platform::same_text(mode, "join"))
    {
        m_auto = AutoStart::Join;
        if (colon != std::string_view::npos)
        {
            m_config.join_address = std::string(text.substr(colon + 1));
        }
    }
    else
    {
        log_warn("session", std::format("GSSCOOP_AUTO='{}' is not host, join or join:<address>; ignored", value));
        return;
    }
    log_info("session", std::format("GSSCOOP_AUTO={}: will {} from the main menu", value,
                                    m_auto == AutoStart::Host ? "host" : "join " + m_config.join_address));
}

void CoopController::handle_auto_start(double now)
{
    if (m_auto == AutoStart::Join && m_config.load_host_world)
    {
        m_auto = AutoStart::Off;
        start_client(0, now);
        return;
    }
    // Hosting, or joining without LoadHostStation, starts in the player's own latest save. The menu
    // enables Continue a moment after it opens, so this waits for it.
    if (!m_menu.continue_latest_save())
    {
        return;
    }
    log_info("session", "GSSCOOP_AUTO: loading your latest save");
    if (m_auto == AutoStart::Host)
    {
        m_pending_host = true;
        m_auto_hosting = true;
    }
    else
    {
        m_pending_join = true;
    }
    m_auto = AutoStart::Off;
}

} // namespace gsscoop::game
