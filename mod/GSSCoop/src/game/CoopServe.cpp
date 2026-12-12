// CoopController: sending the host's world to joiners, held while the host's own new-game intro runs.
#include "CoopController.h"
#include "core/protocol/WorldMessages.h"
#include "game/engine/Log.h"

#include <format>
#include <optional>
#include <Unreal/World.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

constexpr double k_hold_notice_interval = 5.0; // a client gives up after 15 s without one

} // namespace

void CoopController::tick_intro(double now)
{
    if (m_intro.state().seen())
    {
        m_intro.tick(now, {}, false, false, std::nullopt);
        return;
    }
    const std::string map = m_local.map_name(now);
    const bool pawn = m_local.pawn(now) != nullptr;
    m_intro.tick(now, map, pawn, !m_save_share.world_slot().empty(), pawn ? m_local.game_loading(now) : std::nullopt);
}

void CoopController::serve_world(core::PeerId peer, const std::string& name, double now)
{
    m_ui.toast(name + " is loading your world...", now);
    m_world_waits.emplace_back(peer, name);
    const auto& intro = m_intro.state();
    if (intro.holds_world(now))
    {
        log_info("session", std::format("{} is loading your world before joining; your new-game intro is still "
                                        "running, so it gets your world when that is over (about {} s)",
                                        name, intro.seconds_left(now)));
        m_save_after_intro = true;
        m_next_hold_notice = 0;
        hold_waiting_worlds(now);
        return;
    }
    if (intro.fresh(now))
    {
        // A client still on its main menu starts a new game too, so it sees the intro.
        m_session->hold_world(peer, core::WorldWaitReason::NewGame, 0);
    }
    log_info("session", std::format("{} is loading your world before joining; saving it first", name));
    RC::Unreal::UObject* context = m_local.pawn(now);
    m_save_share.save_now(context ? context : m_local.world(now), now);
    serve_waiting_worlds(now);
}

void CoopController::hold_waiting_worlds(double now)
{
    if (now < m_next_hold_notice)
    {
        return;
    }
    m_next_hold_notice = now + k_hold_notice_interval;
    const std::uint16_t seconds = m_intro.state().seconds_left(now);
    for (const auto& [peer, name] : m_world_waits)
    {
        m_session->hold_world(peer, core::WorldWaitReason::Intro, seconds);
    }
}

void CoopController::serve_waiting_worlds(double now)
{
    if (m_world_waits.empty())
    {
        return;
    }
    if (m_intro.state().holds_world(now))
    {
        hold_waiting_worlds(now);
        return;
    }
    RC::Unreal::UObject* pawn = m_local.pawn(now);
    RC::Unreal::UObject* context = pawn ? pawn : m_local.world(now);
    if (std::exchange(m_save_after_intro, false))
    {
        log_info("session", "your intro is over; saving the new world for the players waiting for it");
        m_save_share.save_now(context, now);
    }
    if (m_save_share.saving(now))
    {
        return;
    }
    std::string error;
    const auto save = m_save_share.load(error);
    if (!save && !std::exchange(m_save_retried, true) && m_save_share.save_now(context, now, true))
    {
        log_warn("session", std::format("no save of this world to send ({}); saving again", error));
        return;
    }
    m_save_retried = false;
    for (const auto& [peer, name] : std::exchange(m_world_waits, {}))
    {
        if (save)
        {
            m_session->serve_world(peer, save->data, save->file);
            continue;
        }
        log_error("session",
                  std::format("can't send {} your world ({}); save the game once and try again", name, error));
        m_session->refuse_world(peer,
                                "the host has no save of its world to send (" + error + "); the host should save once");
    }
}

} // namespace gsscoop::game
