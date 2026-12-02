#include "CoopController.h"

#include "HookProbe.h"
#include "Log.h"
#include "core/Authority.h"
#include "core/Version.h"
#include "common/Ini.h"
#include "common/Platform.h"

#include <format>
#include <type_traits>
#include <variant>

namespace gsscoop::game
{
namespace
{

constexpr double k_action_timeout = 10.0;
// Added to the transport's connect timeout: the host answered but never sent Welcome or Reject.
constexpr double k_handshake_grace = 5.0;

// station actors every later sync system refers to; native class names, subclasses included
constexpr const wchar_t* k_shared_actor_classes[] = {L"Shelf", L"FuelStation", L"CashShop", L"TrashBin"};

} // namespace

CoopController::CoopController(platform::Config config, UiBridge& bridge)
    : m_config(std::move(config)), m_ui(bridge), m_net(m_config), m_client_saves(m_config.protect_client_saves)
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
    m_ui.install(m_hooks, m_config.show_overlay, m_config.name_tags);
    if (m_config.no_pause_in_session)
    {
        m_pause.install(m_hooks);
    }
}

CoopController::~CoopController()
{
    m_locks.stop();  // its block callback reads m_entities, which is destroyed before the hooks
    m_checkout.detach();  // same, and the world may be gone, so it leaves the replicas alone
    m_session.reset();
    m_net.shutdown();
}

void CoopController::tick()
{
    if (m_quitting)
    {
        return;
    }
    const double now = platform::now_seconds();
    m_hooks.tick(now);
    m_net.tick(now);
    handle_requests(now);
    handle_commands(now);
    handle_lobby(now);
    handle_menu(now);
    m_authority.set_active(core::suppression_active(m_suppress_mode, m_session != nullptr,
                                                    m_session ? m_session->role() : core::Role::Host));
    update_ui(now);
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
        m_pause.set_active(m_config.no_pause_in_session);
        m_pause.tick(m_local.world(now), m_local.pawn(now));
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
    return m_net.using_steam() ? std::string("the host over Steam") : std::format("{}:{}", m_config.join_address, m_config.port);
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
    if (role == core::Role::Client)
    {
        start_client(0, now);
        return;
    }
    if (!in_game_world(now))
    {
        log_warn("session", "no world loaded yet; load your save first");
        m_ui.toast("Load your save first, then host", now);
        return;
    }
    std::string error;
    core::Transport* transport = m_net.start_host(error);
    begin_session(core::Role::Host, transport, error, now);
}

void CoopController::start_client(std::uint64_t host_steam_id, double now)
{
    if (!in_game_world(now))
    {
        log_warn("session", "no world loaded yet; load your save first");
        m_ui.toast("Load your save first, then join", now);
        return;
    }
    const std::uint64_t host = host_steam_id ? host_steam_id : steam_id_from_address(m_config.join_address).value_or(0);
    if (!m_client_saves.before_join())
    {
        return;
    }
    std::string error;
    core::Transport* transport = m_net.start_client(host, m_config.join_address, error);
    m_join_label = host ? std::string("over Steam") : host_address();
    if (!begin_session(core::Role::Client, transport, error, now))
    {
        m_client_saves.after_leave();
    }
}

bool CoopController::begin_session(core::Role role, core::Transport* transport, const std::string& error,
                                   double now)
{
    if (!transport)
    {
        log_error("net", "could not start: " + error);
        m_ui.toast("Could not start co-op: " + error, now);
        return false;
    }
    const std::string map = m_local.map_name(now);
    m_transport = transport;
    m_session = std::make_unique<core::Session>(
        *m_transport, core::SessionConfig{role, m_config.player_name, m_net.identity()});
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
    m_join_deadline = now + m_net.connect_timeout_seconds() + k_handshake_grace;
    if (role == core::Role::Host)
    {
        log_info("session", std::format("hosting on {}UDP port {} (map '{}', protocol {})",
                                        m_net.using_steam() ? "Steam and " : "", m_config.port, map,
                                        core::k_protocol_version));
        m_ui.toast(m_net.can_invite() || m_net.using_steam() ? "Hosting. Invite friends from the Steam overlay"
                                                             : "Hosting",
                   now);
    }
    else
    {
        log_info("session", std::format("joining {} (gives up after {} s)...", host_address(),
                                        m_net.connect_timeout_seconds()));
    }
    return true;
}

void CoopController::stop(std::string_view reason)
{
    const bool was_client = m_session && m_session->role() == core::Role::Client;
    m_net.stop();
    m_session.reset();
    m_transport = nullptr;
    m_pause.set_active(false);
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
    m_net.stop();
    log_info("session", "session ended (the game is closing)");
}

void CoopController::on_load_map()
{
    m_menu.forget();
    if (m_session)
    {
        stop("loading a map");
    }
    m_client_saves.before_map_load();
}

void CoopController::pump_network(double now)
{
    for (const auto& event : m_transport->poll())
    {
        m_session->handle(event);
    }
    for (const auto& event : m_session->take_events())
    {
        m_ui.on_event(event, m_session->role() == core::Role::Host, now);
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
                log_error("session",
                          std::format("host refused: {} ({})", core::reject_reason_text(e.reason), e.message));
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
            else if constexpr (std::is_same_v<T, core::ev::DlcMismatch>)
            {
                log_warn("session", std::format("{} has a different DLC set ({} only on the host, {} only on the client)",
                                                e.name, e.only_host.size(), e.only_client.size()));
            }
            else if constexpr (std::is_same_v<T, core::ev::Ended>)
            {
                if (!e.reached_host)
                {
                    log_error("session",
                              m_net.using_steam()
                                  ? std::string("could not reach the host over Steam (is the host still in game?)")
                                  : std::format("could not reach the host at {} (wrong IP? host not hosting yet? "
                                                "firewall blocking UDP {}?)",
                                                host_address(), m_config.port));
                }
                stop(e.reason);
            }
        },
        event);
}

void CoopController::handle_commands(double now)
{
    const auto save = [&](const wchar_t* section, const wchar_t* key, const std::string& value) {
        if (!platform::ini_write(m_config.path, section, key, value))
        {
            log_warn("config", "could not save " + narrow(key) + " to GSSCoop.ini");
        }
    };
    for (auto& command : m_ui.bridge().take_commands())
    {
        std::visit(
            [&](auto& c) {
                using T = std::decay_t<decltype(c)>;
                if constexpr (std::is_same_v<T, cmd::Host>)
                {
                    if (!m_session)
                    {
                        start(core::Role::Host, now);
                    }
                }
                else if constexpr (std::is_same_v<T, cmd::Join>)
                {
                    if (!m_session && !find_hosting_friend(now))
                    {
                        start(core::Role::Client, now);
                    }
                }
                else if constexpr (std::is_same_v<T, cmd::Leave>)
                {
                    if (m_session)
                    {
                        stop("left from the co-op tab");
                    }
                }
                else if constexpr (std::is_same_v<T, cmd::Invite>)
                {
                    m_net.invite();
                }
                else if constexpr (std::is_same_v<T, cmd::Kick>)
                {
                    if (m_session && m_session->kick(c.id))
                    {
                        log_info("session", std::format("kicked player {}", c.id));
                    }
                }
                else if constexpr (std::is_same_v<T, cmd::SetName>)
                {
                    m_config.player_name = c.name;
                    save(L"Player", L"Name", c.name);
                }
                else if constexpr (std::is_same_v<T, cmd::SetJoinAddress>)
                {
                    m_config.join_address = c.address;
                    save(L"Network", L"JoinAddress", c.address);
                }
                else if constexpr (std::is_same_v<T, cmd::SetTransport>)
                {
                    m_config.transport = c.kind;
                    m_net.set_pref(transport_pref(c.kind));
                    save(L"Network", L"Transport", c.kind);
                }
                else if constexpr (std::is_same_v<T, cmd::OpenLogs>)
                {
                    platform::open_folder(m_config.path.parent_path().parent_path());
                }
            },
            command);
    }
}

void CoopController::handle_lobby(double now)
{
    if (const auto lobby = m_net.take_launch_lobby())
    {
        log_info("steam", std::format("started from an invite to lobby {}", *lobby));
        m_pending_lobby = lobby;
    }
    for (const auto& event : m_net.take_lobby_events())
    {
        std::visit(
            [&](const auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, net::lobby_ev::Hosting>)
                {
                    log_info("steam", std::format("lobby {} is open to friends", e.lobby_id));
                    if (std::exchange(m_invite_when_hosting, false))
                    {
                        m_net.invite();
                    }
                }
                else if constexpr (std::is_same_v<T, net::lobby_ev::HostFailed>)
                {
                    log_warn("steam", "no lobby, so no invites: " + e.reason);
                    m_ui.toast("Steam invites unavailable: " + e.reason, now);
                }
                else if constexpr (std::is_same_v<T, net::lobby_ev::InviteAccepted>)
                {
                    log_info("steam", std::format("invite to lobby {} accepted", e.lobby_id));
                    if (m_session)
                    {
                        stop("joining a friend's game");
                    }
                    m_pending_lobby = e.lobby_id;
                    m_invite_continue_at = 0;
                    m_ui.toast("Joining your friend's game...", now);
                }
                else if constexpr (std::is_same_v<T, net::lobby_ev::JoinReady>)
                {
                    start_client(e.host_steam_id, now);
                }
                else if constexpr (std::is_same_v<T, net::lobby_ev::JoinFailed>)
                {
                    log_warn("steam", "could not join the lobby: " + e.reason);
                    m_ui.toast("Could not join: " + e.reason, now);
                }
            },
            event);
    }
    // an invite waits until a save is loaded, since the client needs a world to join into
    if (m_pending_lobby && !m_session && in_game_world(now))
    {
        log_info("steam", std::format("joining lobby {}", *m_pending_lobby));
        m_invite_continue_at = 0;
        m_net.join_lobby(*std::exchange(m_pending_lobby, std::nullopt));
    }
}

bool CoopController::find_hosting_friend(double now)
{
    const auto friends = m_net.friends_in_lobbies();
    if (friends.empty())
    {
        return false;
    }
    const auto& host = friends.front();
    log_info("steam", std::format("{} friend(s) in a lobby; joining {} (lobby {})", friends.size(), host.name,
                                  host.lobby_id));
    m_ui.toast("Joining " + host.name + "...", now);
    m_pending_lobby = host.lobby_id;
    m_invite_continue_at = 0;
    return true;
}

bool CoopController::in_game_world(double now)
{
    const std::string map = m_local.map_name(now);
    return !map.empty() && !map.starts_with("Menu") && m_local.pawn(now) != nullptr;
}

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
            m_invite_when_hosting = true;
            start(core::Role::Host, now);
        }
        else if (std::exchange(m_pending_join, false))
        {
            start_client(0, now);
        }
        return;
    }
    if (!m_local.map_name(now).starts_with("Menu"))
    {
        return;
    }
    const auto click = m_menu.tick(now);
    // An invite accepted here joins straight away: load the latest save, then handle_lobby joins.
    // If the save never starts loading (still on the menu), Continue runs again after a while.
    constexpr double k_continue_retry = 10.0;
    const bool may_continue = m_invite_continue_at == 0 || now - m_invite_continue_at > k_continue_retry;
    if (m_pending_lobby && may_continue && m_menu.continue_latest_save())
    {
        log_info("steam", "loading your latest save to join the invite");
        m_invite_continue_at = now;
        return;
    }
    if (click == MainMenuButtons::Click::Host)
    {
        m_pending_host = m_menu.continue_latest_save();
    }
    else if (click == MainMenuButtons::Click::Join)
    {
        if (m_pending_lobby || find_hosting_friend(now))
        {
            return;  // the pending invite loads the latest save on the next tick
        }
        if (m_net.steam_available())
        {
            log_info("steam", "no friend is hosting a co-op game; opening the friends list");
            m_net.invite();  // no lobby yet, so this opens the friends list
            return;
        }
        m_pending_join = true;
        m_menu.continue_latest_save();
    }
}

void CoopController::update_ui(double now)
{
    SessionView view;
    if (m_session)
    {
        const bool host = m_session->role() == core::Role::Host;
        view.mode = host ? core::UiState::Mode::Hosting
                         : (m_session->active() ? core::UiState::Mode::Connected : core::UiState::Mode::Joining);
        view.detail = view.mode == core::UiState::Mode::Joining ? m_join_label : std::string{};
        view.players = m_session->players();
        view.name_tags = m_puppets.name_tags();
    }
    view.steam = m_net.using_steam();
    view.steam_available = m_net.steam_available();
    view.can_invite = m_net.can_invite();

    UiSnapshot settings;
    settings.player_name = m_config.player_name;
    settings.join_address = m_config.join_address;
    settings.transport = m_config.transport;
    const auto& id = m_net.identity();
    settings.versions = std::format("mod {}, protocol {}, game build {}", id.mod_version, core::k_protocol_version,
                                    id.game_build ? std::to_string(id.game_build) : std::string("unknown"));
    m_ui.update(view, settings, now);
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
