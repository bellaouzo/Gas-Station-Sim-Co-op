// CoopController: the co-op worlds screen on the main menu, and loading a co-op world to host it.
#include "CoopController.h"
#include "game/engine/Log.h"

#include <format>
#include <Unreal/World.hpp>
#include <utility>

namespace gsscoop::game
{

void CoopController::handle_world_choice(const MainMenuButtons::Choice& choice, double now)
{
    using Click = MainMenuButtons::Click;
    const auto show = [this](const CoopWorlds::Done& done) {
        m_menu.show_worlds(m_worlds.world_rows(), done.id, done.text);
    };
    std::string error;
    switch (choice.click)
    {
    case Click::OpenWorlds:
        m_menu.show_worlds(m_worlds.world_rows());
        break;
    case Click::WantSaves:
        m_menu.show_saves(m_worlds.save_rows());
        break;
    case Click::ImportSave:
        show(m_worlds.import_save(choice.text));
        break;
    case Click::RenameWorld:
        show(m_worlds.rename(choice.world, choice.text));
        break;
    case Click::DeleteWorld:
        show(m_worlds.remove(choice.world));
        break;
    case Click::NewWorld:
        m_host_new_game = m_new_world = m_menu.open_new_game();
        if (m_host_new_game)
        {
            log_info("session", "new co-op world: it is made and hosted once a map is picked and loaded");
        }
        break;
    case Click::HostWorld:
    case Click::HostWorldCode:
        if (!m_worlds.begin_host(choice.world, error))
        {
            log_warn("session", "could not host the co-op world: " + error);
            m_menu.show_worlds(m_worlds.world_rows(), choice.world, "Could not load it: " + error + ".");
            break;
        }
        stop_rejoining("hosting a co-op world", now);
        m_pending_host = true;
        m_pending_host_code = choice.click == Click::HostWorldCode;
        break;
    default:
        break;
    }
}

bool CoopController::start_new_world()
{
    if (!std::exchange(m_new_world, false))
    {
        return true;
    }
    std::string error;
    if (m_worlds.begin_new_game(error))
    {
        return true;
    }
    log_warn("session",
             std::format("could not make a co-op world ({}); this new game is a single-player one, not hosted", error));
    return false;
}

void CoopController::tick_worlds(double now)
{
    if (m_worlds.active() || m_worlds.loading())
    {
        m_worlds.tick(now, m_local.world(now), in_game_world(now), m_local.map_name(now), player_names());
    }
    if (const auto failure = m_worlds.take_failure())
    {
        m_pending_host = m_pending_host_code = false;
        m_menu.show_worlds(m_worlds.world_rows(), {}, *failure);
    }
}

std::vector<std::string> CoopController::player_names() const
{
    std::vector<std::string> names;
    if (m_session)
    {
        for (const auto& player : m_session->players())
        {
            names.push_back(player.name);
        }
    }
    if (names.empty())
    {
        names.push_back(shown_name());
    }
    return names;
}

} // namespace gsscoop::game
