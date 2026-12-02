#include "CoopController.h"

#include "HookProbe.h"
#include "Log.h"
#include "core/Authority.h"
#include "core/Version.h"
#include "common/Platform.h"

#include <format>
#include <type_traits>
#include <variant>

namespace gsscoop::game
{
namespace
{

const char* reject_text(core::RejectReason r)
{
    switch (r)
    {
    case core::RejectReason::Version:
        return "version mismatch";
    case core::RejectReason::MapMismatch:
        return "different map";
    case core::RejectReason::Full:
        return "session full";
    }
    return "rejected";
}

// station actors every later sync system refers to; native class names, subclasses included
constexpr const wchar_t* k_shared_actor_classes[] = {L"Shelf", L"FuelStation", L"CashShop", L"TrashBin"};

} // namespace

CoopController::CoopController(platform::Config config) : m_config(std::move(config))
{
    set_verbose(m_config.verbose_log);
    if (m_config.hook_probe)
    {
        add_hook_probe(m_hooks);
    }
    m_suppress_mode = core::suppress_mode_from_int(m_config.suppress_client_logic);
    if (m_suppress_mode != core::SuppressMode::Off)
    {
        m_authority.install(m_hooks);
    }
    if (m_config.lock_stations)
    {
        m_locks.install(m_hooks);
    }
    const auto save_dir = platform::default_save_dir();
    if (!save_dir.empty())
    {
        m_saves.emplace(save_dir, save_dir.parent_path() / "GSSCoop");
        if (m_saves->armed())
        {
            log_info("saves", "your saves from an earlier co-op session are backed up; they go back before the next map loads");
        }
    }
}

CoopController::~CoopController()
{
    m_locks.stop();  // its block callback reads m_entities, which is destroyed before the hooks
    m_transport.stop();
}

void CoopController::tick()
{
    const double now = platform::now_seconds();
    m_hooks.tick(now);
    handle_requests(now);
    m_authority.set_active(core::suppression_active(m_suppress_mode, m_session != nullptr,
                                                    m_session ? m_session->role() : core::Role::Host));
    if (!m_session)
    {
        return;
    }

    // leaving the map (menu, reload) ends the session since the worlds no longer match
    const std::string map = m_local.map_name(now);
    if (!map.empty() && map != m_session_map)
    {
        stop(std::format("map changed to '{}'", map));
        return;
    }

    pump_network(now);
    if (m_session)
    {
        send_local_pose(now);
        m_puppets.update(m_local.world(now), now);
        sync_entities(now);
    }
}

void CoopController::sync_entities(double now)
{
    m_entities.tick(now);
    for (const auto& msg : m_entities.take_outgoing())
    {
        m_session->broadcast(msg);
    }
    m_money.tick(*m_session, now);
    m_clock.tick(*m_session, now);
    m_shelves.tick(*m_session, m_entities, now);
    m_warehouse.tick(*m_session, now);
    m_locks.tick(*m_session, m_entities, now);
}

void CoopController::handle_requests(double now)
{
    const bool host = m_host_requested.exchange(false);
    const bool join = m_join_requested.exchange(false);
    if (!host && !join)
    {
        return;
    }
    if (m_session)
    {
        stop("left by key press");
        return;
    }
    start(host ? core::Role::Host : core::Role::Client, now);
}

void CoopController::start(core::Role role, double now)
{
    const std::string map = m_local.map_name(now);
    if (map.empty())
    {
        log_warn("session", "no world loaded yet; load your save first");
        return;
    }

    if (role == core::Role::Client && !protect_saves())
    {
        return;
    }

    std::string error;
    const bool ok = role == core::Role::Host
                        ? m_transport.start_host(m_config.port, core::k_max_players - 1, error)
                        : m_transport.start_client(m_config.join_address, m_config.port, error);
    if (!ok)
    {
        log_error("net", "could not start: " + error);
        return;
    }

    m_session = std::make_unique<core::Session>(m_transport, core::SessionConfig{role, m_config.player_name});
    m_entities.start(role);
    if (m_config.share_money)
    {
        m_money.start(role);
    }
    if (m_config.sync_time)
    {
        m_clock.start(role);
    }
    if (m_config.share_shelves)
    {
        m_shelves.start(role);
    }
    if (m_config.share_warehouse)
    {
        m_warehouse.start(role);
    }
    if (m_config.lock_stations)
    {
        m_locks.start(role);
    }
    if (role == core::Role::Host)
    {
        for (const auto* cls : k_shared_actor_classes)
        {
            m_entities.add_all_of(cls);
        }
        m_entities.take_outgoing();  // nobody has joined yet; joiners get the snapshot
    }
    m_session->set_map(map);
    m_session_map = map;
    m_next_send = now;
    if (role == core::Role::Host)
    {
        log_info("session", std::format("hosting on UDP port {} (map '{}', protocol {})", m_config.port, map,
                                        core::k_protocol_version));
    }
    else
    {
        log_info("session", std::format("joining {}:{} ...", m_config.join_address, m_config.port));
    }
}

void CoopController::stop(std::string_view reason)
{
    const bool was_client = m_session && m_session->role() == core::Role::Client;
    m_transport.stop();
    m_session.reset();
    m_puppets.clear();
    m_entities.stop();
    m_money.stop();
    m_clock.stop();
    m_shelves.stop();
    m_warehouse.stop();
    m_locks.stop();
    m_session_map.clear();
    log_info("session", std::format("session ended ({})", reason));
    if (was_client && m_saves && m_saves->armed())
    {
        restore_saves("on leaving");
        // This world still holds co-op state, so keep guarding until the next map load.
        if (m_saves->arm().ok)
        {
            log_info("saves", "anything the game saves before you return to the menu or load a save is set aside");
        }
    }
}

void CoopController::on_load_map()
{
    if (m_session)
    {
        stop("loading a map");
    }
    restore_saves("before the map loads");
}

bool CoopController::protect_saves()
{
    if (!m_config.protect_client_saves)
    {
        return true;
    }
    if (!m_saves)
    {
        log_error("saves", "can't find your save folder (LOCALAPPDATA is not set), so not joining. "
                           "Set ProtectClientSaves=0 in GSSCoop.ini to join anyway.");
        return false;
    }
    const auto result = m_saves->arm();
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

void CoopController::restore_saves(std::string_view when)
{
    if (!m_saves || !m_saves->armed() || m_saves->held_by_other_instance())
    {
        return;
    }
    const auto result = m_saves->restore();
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
                                      m_saves->set_aside_root().string()));
    }
}

void CoopController::pump_network(double now)
{
    for (const auto& event : m_transport.poll())
    {
        m_session->handle(event);
    }
    for (const auto& event : m_session->take_events())
    {
        apply(event, now);
        if (!m_session)
        {
            return;  // apply() ended the session
        }
    }
}

void CoopController::apply(const core::SessionEvent& event, double now)
{
    std::visit(
        [&](const auto& e) {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, core::ev::Welcomed>)
            {
                log_info("session", std::format("joined as player {}", e.your_id));
            }
            else if constexpr (std::is_same_v<T, core::ev::Rejected>)
            {
                log_error("session", std::format("host refused: {} ({})", reject_text(e.reason), e.message));
            }
            else if constexpr (std::is_same_v<T, core::ev::RemoteJoined>)
            {
                m_puppets.add(e.player);
                if (m_session->role() == core::Role::Host)
                {
                    for (const auto& msg : m_entities.snapshot())
                    {
                        m_session->send_to_player(e.player.id, msg);
                    }
                    m_money.on_join(*m_session, e.player.id, now);
                    m_clock.on_join(*m_session, e.player.id, now);
                    m_shelves.on_join(*m_session, m_entities, e.player.id);
                    m_warehouse.on_join(*m_session, e.player.id, now);
                    m_locks.on_join(*m_session, e.player.id);
                }
            }
            else if constexpr (std::is_same_v<T, core::ev::WarehouseDelta>)
            {
                m_warehouse.on_delta(*m_session, e.delta, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::WarehouseContents>)
            {
                m_warehouse.on_contents(e.contents);
            }
            else if constexpr (std::is_same_v<T, core::ev::WarehouseStock>)
            {
                m_warehouse.on_stock(e.stock);
            }
            else if constexpr (std::is_same_v<T, core::ev::ShelfDelta>)
            {
                m_shelves.on_delta(*m_session, m_entities, e.delta);
            }
            else if constexpr (std::is_same_v<T, core::ev::ShelfContents>)
            {
                m_shelves.on_contents(e.contents);
            }
            else if constexpr (std::is_same_v<T, core::ev::ShelfStock>)
            {
                m_shelves.on_stock(e.stock);
            }
            else if constexpr (std::is_same_v<T, core::ev::TimeSync>)
            {
                m_clock.on_sync(e.time, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::MoneyDelta>)
            {
                m_money.on_delta(*m_session, e.from, e.delta, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::MoneyState>)
            {
                m_money.on_state(*m_session, e.balance, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::EntityBound>)
            {
                m_entities.on_bind(e.bind);
            }
            else if constexpr (std::is_same_v<T, core::ev::EntityGone>)
            {
                m_entities.on_gone(e.id);
            }
            else if constexpr (std::is_same_v<T, core::ev::RemoteLeft>)
            {
                m_puppets.remove(e.id);
                if (m_session->role() == core::Role::Host)
                {
                    m_locks.on_left(*m_session, e.id);
                }
            }
            else if constexpr (std::is_same_v<T, core::ev::LockClaim>)
            {
                m_locks.on_claim(*m_session, e.from, e.station);
            }
            else if constexpr (std::is_same_v<T, core::ev::LockRelease>)
            {
                m_locks.on_release(*m_session, e.from, e.station);
            }
            else if constexpr (std::is_same_v<T, core::ev::LockState>)
            {
                m_locks.on_state(e.state);
            }
            else if constexpr (std::is_same_v<T, core::ev::RemoteTransform>)
            {
                if (m_config.sync_players)
                {
                    m_puppets.push(e.transform, now);
                }
            }
            else if constexpr (std::is_same_v<T, core::ev::Ended>)
            {
                stop(e.reason);
            }
        },
        event);
}

void CoopController::send_local_pose(double now)
{
    if (!m_config.sync_players || now < m_next_send || !m_session->active())
    {
        return;
    }
    m_next_send = now + core::k_send_interval;
    if (const auto pose = m_local.sample(now))
    {
        m_session->send_local_pose(*pose, now);
    }
}

} // namespace gsscoop::game
