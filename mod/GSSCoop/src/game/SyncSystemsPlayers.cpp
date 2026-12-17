#include "core/protocol/Protocol.h"
#include "game/engine/Log.h"
#include "SyncSystems.h"

#include <cstdint>
#include <format>
#include <string_view>
#include <utility>

namespace gsscoop::game
{
namespace
{

// For the rare calls, where every failure gets its line.
template <class Fn> void attempt(std::string_view name, const char* what, Fn&& fn)
{
    try
    {
        fn();
    }
    catch (...)
    {
        log_error("session", std::format("{} {} failed: {}", name, what, core::current_error()));
    }
}

} // namespace

void SyncSystems::joined(SyncContext& ctx, const core::PlayerInfo& player)
{
    m_puppets.add(player);
    if (ctx.role != core::Role::Host)
    {
        return;
    }
    for (const auto& msg : m_entities.snapshot())
    {
        m_out.to_player(player.id, msg);
    }
    for (const Entry& e : m_list)
    {
        attempt(e.name, "on_join", [&] { e.system->on_join(ctx, player.id); });
    }
}

void SyncSystems::resync(SyncContext& ctx, core::PlayerId player, std::uint8_t parts)
{
    namespace part = core::digest_part;
    if (parts & part::k_entities)
    {
        const auto binds = m_entities.snapshot();
        for (const auto& msg : binds)
        {
            m_out.to_player(player, msg);
        }
        m_out.to_player(player, core::EntitiesSyncedMsg{static_cast<std::uint32_t>(binds.size())});
    }
    const std::pair<std::uint8_t, SyncSystem*> systems[] = {{part::k_money, &m_economy.money},
                                                            {part::k_time, &m_economy.clock},
                                                            {part::k_shelves, &m_shelves},
                                                            {part::k_warehouse, &m_warehouse},
                                                            {part::k_tank, &m_fuel_tank}};
    for (const auto& [bit, system] : systems)
    {
        if (parts & bit)
        {
            attempt(system_name(*system), "resync", [&] { system->on_join(ctx, player); });
        }
    }
}

void SyncSystems::left(SyncContext& ctx, const core::ev::RemoteLeft& e)
{
    if (ctx.role == core::Role::Host && e.held)
    {
        log_info("session", std::format("player {} ({}) dropped; holding their slot for {:.0f} min", e.id, e.name,
                                        core::k_rejoin_grace / 60));
    }
    else if (ctx.role == core::Role::Host && e.timed_out)
    {
        log_warn("session", std::format("player {} stopped responding (game crashed or connection lost)", e.id));
    }
    for (const Entry& entry : m_list)
    {
        attempt(entry.name, "on_left", [&] { entry.system->on_left(ctx, e.id); });
    }
    m_puppets.remove(e.id);
}

} // namespace gsscoop::game
