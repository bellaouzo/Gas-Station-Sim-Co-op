#include "CoopController.h"

#include "common/Ini.h"
#include "common/Platform.h"
#include "core/session/SessionPump.h"
#include "core/sync/Authority.h"
#include "core/Version.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookProbe.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"

#include <format>
#include <type_traits>
#include <Unreal/World.hpp>
#include <utility>
#include <variant>

namespace gsscoop::game
{
namespace
{

// Added to the transport's connect timeout: the host answered but never sent Welcome or Reject.
constexpr double k_handshake_grace = 5.0;

// How long the status keeps saying why the host ended the session.
constexpr double k_end_notice_seconds = 20.0;

// F9 loads the newest save. On a joined client that is the host's world or one of its own guarded saves.
constexpr const char* k_quick_load =
    "/Game/Blueprints/PlayerCharacter_BP.PlayerCharacter_BP_C:InpActEvt_F9_K2Node_InputKeyEvent_8";

} // namespace

CoopController::CoopController(platform::Config config, UiBridge& bridge)
    : m_config(std::move(config)), m_ui(bridge), m_net(m_config), m_client_saves(m_config.protect_client_saves)
{
    apply_log_setting();
    if (m_config.migrated)
    {
        log_info("config", "GSSCoop.ini moved to the new layout with your settings; the old file is GSSCoop.old.ini");
    }
    if (m_config.hook_probe)
    {
        add_hook_probe(m_hooks);
    }
    m_suppress_mode = m_config.always_hide_own_customers ? core::SuppressMode::Always
                      : m_config.share_customers         ? core::SuppressMode::Client
                                                         : core::SuppressMode::Off;
    m_sync.install(m_hooks, m_suppress_mode != core::SuppressMode::Off);
    m_ui.install(m_hooks, m_config.show_overlay, m_config.name_tags, m_config.path.parent_path().parent_path() / "ui");
    m_menu.install(m_hooks);
    m_save_share.install(m_hooks);
    m_hooks.block(k_quick_load, "save", [this](HookCall&) {
        const bool client = m_session && m_session->role() == core::Role::Client;
        if (client)
        {
            log_info("save", "skipped the quick load (F9): loading a save while joined would leave the host's world");
        }
        else if (m_left_host_world)
        {
            log_info("save", "skipped the quick load (F9): this is still the host's world; load your own save from "
                             "the main menu");
        }
        return client || m_left_host_world;
    });
    if (m_config.no_pause_in_session)
    {
        m_pause.install(m_hooks);
    }
    read_auto_start();
}

CoopController::~CoopController()
{
    m_sync.detach();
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
    tick_rejoin(now);
    tick_world_join(now);
    m_sync.set_suppressing(core::suppression_active(m_suppress_mode, m_session != nullptr,
                                                    m_session ? m_session->role() : core::Role::Host));
    update_ui(now);
    tick_host_tools(now);
    if (m_sync.puppet_sweep_due() && in_game_world(now))
    {
        m_sync.sweep_puppets(now);
    }
    m_save_share.follow_up(
        m_session && m_session->role() == core::Role::Host, [this] { return m_sync.unsaved(); },
        [this, now]() -> RC::Unreal::UObject* {
            RC::Unreal::UObject* pawn = m_local.pawn(now);
            return pawn ? pawn : m_local.world(now);
        },
        now);
    if (!m_session)
    {
        return;
    }

    // leaving the map (menu, reload) ends the session since the worlds no longer match
    const std::string map = m_local.map_name(now);
    if (!map.empty() && map != m_session_map)
    {
        stop(std::format("map changed to '{}'", map), core::LeaveReason::LeftWorld);
        return;
    }

    pump_network(now);
    if (m_session)
    {
        serve_waiting_worlds(now);
        m_session->tick(now);
    }
    check_join_deadline(now);
    if (m_session)
    {
        send_local_pose(now);
        m_pause.set_active(m_config.no_pause_in_session);
        m_pause.tick(m_local.world(now), m_local.pawn(now));
        m_sync.update(m_local.world(now), m_local.character(now), now);
        m_sync.tick(*m_session, now);
        for (auto& notice : m_sync.take_notices())
        {
            m_ui.toast(std::move(notice.text), now, notice.kind);
        }
    }
    if (m_transport)
    {
        m_transport->flush();
    }
    warn_send_failures(now);
}

void CoopController::check_join_deadline(double now)
{
    if (!m_session || m_session->role() != core::Role::Client || m_session->active() || now < m_join_deadline)
    {
        return;
    }
    log_error("session",
              std::format("{} answered but never accepted the join; is it running the same GSSCoop?", host_address()));
    leave_host("no answer from the host", false, now, m_rejoin.active());
}

std::string CoopController::host_address() const
{
    return m_net.using_steam() ? std::string("the host over Steam")
                               : std::format("{}:{}", m_config.join_address, m_config.port);
}

void CoopController::request_action(core::ActionId action, core::NetId entity, core::Bytes args, core::ActionDone done)
{
    m_sync.request_action(m_session.get(), action, entity, std::move(args), std::move(done), platform::now_seconds());
}

void CoopController::handle_requests(double now)
{
    if (m_dump_requested.exchange(false))
    {
        dump_state(now);
    }
    const bool host = m_host_requested.exchange(false);
    const bool join = m_join_requested.exchange(false);
    if (!host && !join)
    {
        return;
    }
    if (m_world_join.busy() || m_session)
    {
        leave("left by key press", now);
        return;
    }
    start(host ? core::Role::Host : core::Role::Client, now);
}

bool CoopController::begin_session(core::Role role, core::Transport* transport, const std::string& error,
                                   const std::string& room, double now)
{
    if (!transport)
    {
        log_error("net", "could not start: " + error);
        m_ui.toast("Could not start co-op: " + error, now, core::ToastKind::Error);
        return false;
    }
    const std::string map = m_local.map_name(now);
    m_transport = transport;
    core::SessionConfig config{role, shown_name(), m_net.identity()};
    config.room = room;
    m_sent_token = role == core::Role::Client ? saved_rejoin_token() : 0;
    config.rejoin_token = m_sent_token;
    m_session = std::make_unique<core::Session>(*m_transport, std::move(config));
    m_sync.start(*m_session, core::suppression_active(m_suppress_mode, true, role), now);
    m_session->set_map(map);
    m_session_map = map;
    m_next_send = now;
    m_join_deadline = now + m_net.connect_timeout_seconds() + k_handshake_grace;
    if (role == core::Role::Host)
    {
        log_info("session",
                 std::format("hosting on {}UDP port {} (map '{}', protocol {})",
                             m_net.using_steam() ? "Steam and " : "", m_config.port, map, core::k_protocol_version));
        if (m_host_code.empty())
        {
            m_ui.toast(m_net.can_invite() || m_net.using_steam() ? "Hosting. Invite friends from the Steam overlay"
                                                                 : "Hosting",
                       now);
        }
    }
    else
    {
        log_info("session",
                 std::format("joining {} (gives up after {} s)...", host_address(), m_net.connect_timeout_seconds()));
    }
    return true;
}

void CoopController::stop(std::string_view reason, core::LeaveReason why, bool keep_rejoin)
{
    const bool was_client = m_session && m_session->role() == core::Role::Client;
    if (m_session)
    {
        m_session->say_goodbye(why);
    }
    m_net.stop();
    m_end_notice_until = 0;
    m_session.reset();
    m_transport = nullptr;
    m_pause.set_active(false);
    m_sync.stop();
    m_sync.set_suppressing(false); // not left to the next tick: a map load may come first
    m_session_map.clear();
    m_host_code.clear();
    m_world_waits.clear();
    log_info("session", std::format("session ended ({})", reason));
    if (was_client)
    {
        m_client_saves.after_leave();
        m_left_host_world = true;
        if (!keep_rejoin)
        {
            forget_rejoin();
        }
    }
}

void CoopController::on_game_quit()
{
    if (m_quitting)
    {
        return;
    }
    m_quitting = true;
    restore_at_quit();
    if (m_rejoin.active() || (m_session && m_session->role() == core::Role::Client))
    {
        forget_rejoin();
    }
    if (!m_session)
    {
        return;
    }
    // Puppets and replicas go down with the world, so only the network is closed here. A client's
    // saves stay set aside; the next map load after a restart puts them back, as after a crash.
    m_session->say_goodbye(core::LeaveReason::Quit);
    m_net.stop_for_quit();
    log_info("session", "session ended (the game is closing)");
}

void CoopController::on_load_map(std::wstring_view map)
{
    FunctionCall::clear_cache();
    clear_lookup_cache();
    ReplicaSpawner::clear_failed();
    m_hooks.detach_blueprint();
    m_menu.forget();
    m_save_share.on_load_map();
    m_sync.on_load_map();
    if (m_tools)
    {
        m_tools->on_load_map();
    }
    map = map.substr(map.find_last_of(L'/') + 1);
    m_world_join.on_load_map(narrow(map.substr(0, map.find(L'.'))));
    if (m_session)
    {
        stop("loading a map", core::LeaveReason::LeftWorld);
    }
    m_client_saves.before_map_load();
    m_left_host_world = false;
}

void CoopController::pump_network(double now)
{
    core::pump_session(*m_session, m_transport->poll(), [&](const core::SessionEvent& event) {
        m_ui.on_event(event, m_session->role() == core::Role::Host, now);
        if (!m_sync.apply(*m_session, event, now))
        {
            apply(event, now);
        }
        return m_session != nullptr; // apply() may have ended the session
    });
}

void CoopController::apply(const core::SessionEvent& event, double now)
{
    std::visit(
        [&](const auto& e) {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, core::ev::Welcomed>)
            {
                log_info("session", std::format("joined {} as player {}", host_address(), e.your_id));
                on_welcomed(e, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::Rejected>)
            {
                log_error("session",
                          std::format("host refused: {} ({})", core::reject_reason_text(e.reason), e.message));
                leave_host(std::format("refused by the host: {}", core::reject_reason_text(e.reason)),
                           m_session->active(), now);
            }
            else if constexpr (std::is_same_v<T, core::ev::WorldRequested>)
            {
                serve_world(e.peer, e.name, now);
            }
            else if constexpr (std::is_same_v<T, core::ev::DlcMismatch>)
            {
                log_warn("session",
                         std::format("{} has a different DLC set ({} only on the host, {} only on the client)", e.name,
                                     e.only_host.size(), e.only_client.size()));
            }
            else if constexpr (std::is_same_v<T, core::ev::Truncated>)
            {
                log_warn("net", std::format("message type {} had a name or list too long to send and was cut short; "
                                            "the other side gets an incomplete copy",
                                            static_cast<int>(e.type)));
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
                on_session_ended(e, now);
            }
        },
        event);
}

void CoopController::leave_host(const std::string& reason, bool joined, double now, bool keep_rejoin)
{
    stop(reason, core::LeaveReason::Stopped, keep_rejoin);
    m_end_notice = sentence(reason);
    m_end_notice_until = now + k_end_notice_seconds;
    return_to_menu(joined, now);
}

void CoopController::leave(std::string_view reason, double now)
{
    if (m_world_join.busy())
    {
        // The host's world may be half loaded, so it isn't left for the menu here; F9 stays blocked instead.
        m_left_host_world = m_world_join.cancel(reason) || m_left_host_world;
        return;
    }
    if (!m_session)
    {
        return;
    }
    const bool client = m_session->role() == core::Role::Client;
    const bool joined = m_session->active();
    stop(reason);
    if (client)
    {
        return_to_menu(joined, now);
    }
}

void CoopController::return_to_menu(bool joined, double now)
{
    if ((!joined && !m_config.load_host_world) || !in_game_world(now))
    {
        return; // still in its own untouched world, or already out of it
    }
    // The world here is the host's (or this player's own with the host's changes), and the game won't
    // keep any of it, so playing on would be lost work.
    if (open_main_menu(m_local.world(now)))
    {
        log_info("session", "going back to the main menu, since this world was the host's");
        return;
    }
    log_error("session", "could not open the main menu; leave to it yourself, nothing here will be saved");
    m_ui.toast("Return to the main menu: this world is the host's and won't be saved", now, core::ToastKind::Error);
}

void CoopController::serve_world(core::PeerId peer, const std::string& name, double now)
{
    log_info("session", std::format("{} is loading your world before joining; saving it first", name));
    m_ui.toast(name + " is loading your world...", now);
    m_world_waits.emplace_back(peer, name);
    RC::Unreal::UObject* context = m_local.pawn(now);
    m_save_share.save_now(context ? context : m_local.world(now), now);
    serve_waiting_worlds(now);
}

void CoopController::serve_waiting_worlds(double now)
{
    if (m_world_waits.empty() || m_save_share.saving(now))
    {
        return;
    }
    std::string error;
    const auto save = m_save_share.load(error);
    for (const auto& [peer, name] : std::exchange(m_world_waits, {}))
    {
        if (save)
        {
            m_session->serve_world(peer, save->data, save->file);
            continue;
        }
        log_error("session",
                  std::format("can't send {} your save ({}); save the game once and try again", name, error));
        m_session->refuse_world(peer, "the host has no save to send (" + error + "); the host should save once");
    }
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
                        start(core::Role::Host, now, c.by_code);
                    }
                }
                else if constexpr (std::is_same_v<T, cmd::JoinCode>)
                {
                    join_by_code(c.code, now);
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
                    leave("left from the co-op tab", now);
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
                    save(L"Connection", L"HostAddress", c.address);
                }
                else if constexpr (std::is_same_v<T, cmd::SetRoomCode>)
                {
                    m_config.room_code = c.code;
                    save(L"Connection", L"RoomCode", c.code);
                }
                else if constexpr (std::is_same_v<T, cmd::SetTransport>)
                {
                    m_config.transport = c.kind;
                    m_net.set_pref(transport_pref(c.kind));
                    save(L"Connection", L"Method", c.kind);
                }
                else if constexpr (std::is_same_v<T, cmd::OpenLogs>)
                {
                    platform::open_folder(m_config.path.parent_path().parent_path());
                }
                else if constexpr (std::is_same_v<T, cmd::DumpState>)
                {
                    dump_state(now);
                }
            },
            command);
    }
}

void CoopController::update_ui(double now)
{
    using Mode = core::UiState::Mode;
    SessionView view;
    auto& status = view.status;
    status.kind = m_net.using_steam() ? core::UiState::TransportKind::Steam : core::UiState::TransportKind::Enet;
    status.target = m_join_label;
    if (m_session)
    {
        const bool host = m_session->role() == core::Role::Host;
        status.mode = host ? Mode::Hosting : (m_session->active() ? Mode::Connected : Mode::Joining);
        status.room_code = host ? m_host_code : std::string{};
        view.players = m_session->players();
        view.name_tags = m_sync.name_tags();
    }
    else if (now < m_end_notice_until)
    {
        status.mode = Mode::Ended;
        status.reason = m_end_notice;
    }
    if (m_world_join.busy())
    {
        const auto progress = m_world_join.progress();
        status.mode = Mode::Joining;
        status.stage = progress.stage;
        status.progress = progress.fraction;
        status.received = progress.received;
        status.total = progress.total;
    }
    else if (m_lobby_wait && !m_session)
    {
        status.mode = Mode::Joining;
        status.stage = core::UiState::JoinStage::FindingRoom;
        status.target = m_lobby_wait->target;
    }
    view.steam_available = m_net.steam_available();
    view.can_invite = m_net.can_invite();

    UiSnapshot settings;
    settings.player_name = m_config.player_name;
    settings.join_address = m_config.join_address;
    settings.room_code = m_config.room_code;
    settings.transport = m_config.transport;
    const auto& id = m_net.identity();
    settings.versions = std::format("mod {}, protocol {}, game build {}", id.mod_version, core::k_protocol_version,
                                    id.game_build ? std::to_string(id.game_build) : std::string("unknown"));
    fill_net_stats(settings);
    m_ui.update(view, settings, now);
    m_menu.set_status(m_ui.menu_line(now));
}

void CoopController::send_local_pose(double now)
{
    if (!m_config.sync_players || now < m_next_send || !m_session->active())
    {
        return;
    }
    // from when it was due, so 60 fps sends at 20 Hz and not every fourth frame
    const bool on_time = now - m_next_send < core::k_send_interval * 0.5;
    m_next_send = (on_time ? m_next_send : now) + core::k_send_interval;
    if (const auto pose = m_local.sample(now))
    {
        m_session->send_local_pose(*pose, now);
    }
}

} // namespace gsscoop::game
