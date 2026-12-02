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

constexpr double k_action_timeout = 10.0;
// Past the transport's connect timeout: the host answered but never sent Welcome or Reject.
constexpr double k_handshake_timeout = 10.0;

// station actors every later sync system refers to; native class names, subclasses included
constexpr const wchar_t* k_shared_actor_classes[] = {L"Shelf", L"FuelStation", L"CashShop", L"TrashBin"};

} // namespace

CoopController::CoopController(platform::Config config)
    : m_config(std::move(config)), m_client_saves(m_config.protect_client_saves)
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
    if (m_config.share_customers)
    {
        m_customers.install(m_hooks);
    }
    if (m_config.share_customers && m_config.serve_host_customers)
    {
        m_checkout.install(m_hooks);
    }
}

CoopController::~CoopController()
{
    m_locks.stop();  // its block callback reads m_entities, which is destroyed before the hooks
    m_checkout.detach();  // same, and the world may be gone, so it leaves the replicas alone
    m_transport.stop();
}

void CoopController::tick()
{
    if (m_quitting)
    {
        return;
    }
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
    check_join_deadline(now);
    if (m_session)
    {
        send_local_pose(now);
        m_puppets.update(m_local.world(now), m_local.pawn(now), now);
        m_customers.update(m_local.world(now), now);
        sync_entities(now);
    }
}

void CoopController::check_join_deadline(double now)
{
    if (!m_session || m_session->role() != core::Role::Client || m_session->active() || now < m_join_deadline)
    {
        return;
    }
    log_error("session", std::format("{} answered but never accepted the join; is it running the same GSSCoop?",
                                     host_address()));
    stop("no answer from the host");
}

std::string CoopController::host_address() const
{
    return std::format("{}:{}", m_config.join_address, m_config.port);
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
    m_customers.tick(*m_session, now);
    if (m_session->role() == core::Role::Client && m_customers.showing_replicas())
    {
        m_notifications.tick(m_customers.tasks(), now);
    }
    m_checkout.tick(*m_session, now);
    m_action_client.expire(now, k_action_timeout);
}

void CoopController::request_action(core::ActionId action, core::NetId entity, core::Bytes args,
                                    core::ActionDone done)
{
    if (!m_session || m_session->role() != core::Role::Client || !m_session->active())
    {
        if (done)
        {
            done(core::ActionOutcome{0, action, entity, core::ActionStatus::TimedOut, {}});
        }
        return;
    }
    m_session->send_to_host(
        m_action_client.request(action, entity, std::move(args), platform::now_seconds(), std::move(done)));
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

    if (role == core::Role::Client && !m_client_saves.before_join())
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
    if (m_config.share_customers)
    {
        // Replicas only replace customers the client no longer spawns itself.
        m_customers.start(role, m_entities, core::suppression_active(m_suppress_mode, true, role));
        if (m_config.serve_host_customers)
        {
            m_checkout.start(role, m_entities, m_customers);
        }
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
    m_join_deadline = now + k_handshake_timeout;
    if (role == core::Role::Host)
    {
        log_info("session", std::format("hosting on UDP port {} (map '{}', protocol {})", m_config.port, map,
                                        core::k_protocol_version));
    }
    else
    {
        log_info("session", std::format("joining {} (gives up after {} s)...", host_address(),
                                        net::EnetTransport::k_connect_timeout.count() / 1000));
    }
}

void CoopController::stop(std::string_view reason)
{
    const bool was_client = m_session && m_session->role() == core::Role::Client;
    m_transport.stop();
    m_session.reset();
    m_checkout.stop();  // first: it takes the replicas out of the register queue
    m_notifications.stop();
    m_puppets.clear();
    m_entities.stop();
    m_money.stop();
    m_clock.stop();
    m_shelves.stop();
    m_warehouse.stop();
    m_locks.stop();
    m_customers.stop();
    m_action_client.fail_all();
    m_session_map.clear();
    log_info("session", std::format("session ended ({})", reason));
    if (was_client)
    {
        m_client_saves.after_leave();
    }
}

void CoopController::on_game_quit()
{
    if (m_quitting)
    {
        return;
    }
    m_quitting = true;
    if (!m_session)
    {
        return;
    }
    // Puppets and replicas go down with the world, so only the network is closed here. A client's
    // saves stay set aside; the next map load after a restart puts them back, as after a crash.
    m_transport.stop();
    log_info("session", "session ended (the game is closing)");
}

void CoopController::on_load_map()
{
    if (m_session)
    {
        stop("loading a map");
    }
    m_client_saves.before_map_load();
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
                log_info("session", std::format("joined {} as player {}", host_address(), e.your_id));
            }
            else if constexpr (std::is_same_v<T, core::ev::Rejected>)
            {
                log_error("session", std::format("host refused: {} ({})", reject_text(e.reason), e.message));
                stop("refused by the host");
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
                    m_customers.on_join(*m_session, e.player.id);
                    m_checkout.on_join(*m_session, e.player.id);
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
                    if (e.timed_out)
                    {
                        log_warn("session", std::format("player {} stopped responding (game crashed or connection lost)",
                                                        e.id));
                    }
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
            else if constexpr (std::is_same_v<T, core::ev::ActionRequest>)
            {
                auto out = m_action_host.handle(e.from, e.request);
                m_session->send_to_player(e.from, out.result);
                if (out.applied)
                {
                    m_session->broadcast(*out.applied);
                }
            }
            else if constexpr (std::is_same_v<T, core::ev::CustomerSpawn>)
            {
                m_customers.on_spawn(e.spawn);
            }
            else if constexpr (std::is_same_v<T, core::ev::CustomerGone>)
            {
                m_checkout.on_customer_gone(e.id);
                m_customers.on_gone(e.id);
            }
            else if constexpr (std::is_same_v<T, core::ev::AiTransforms>)
            {
                m_customers.on_transforms(e.transforms, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::CustomerAnim>)
            {
                m_customers.on_anim(e.anim);
            }
            else if constexpr (std::is_same_v<T, core::ev::CustomerMontage>)
            {
                m_customers.on_montage(e.montage);
            }
            else if constexpr (std::is_same_v<T, core::ev::CustomerTask>)
            {
                m_customers.on_task(e.task);
                m_checkout.on_task(e.task);
            }
            else if constexpr (std::is_same_v<T, core::ev::CheckoutBasket>)
            {
                m_checkout.on_basket(e.basket);
            }
            else if constexpr (std::is_same_v<T, core::ev::CheckoutResult>)
            {
                m_checkout.on_result(e.from, e.result);
            }
            else if constexpr (std::is_same_v<T, core::ev::ActionResult>)
            {
                m_action_client.on_result(e.result);
            }
            else if constexpr (std::is_same_v<T, core::ev::ActionApplied>)
            {
                m_action_client.on_applied(e.applied);
            }
            else if constexpr (std::is_same_v<T, core::ev::Ended>)
            {
                if (!e.reached_host)
                {
                    log_error("session", std::format("could not reach the host at {} (wrong IP? host not on F6 yet? "
                                                     "firewall blocking UDP {}?)",
                                                     host_address(), m_config.port));
                }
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
