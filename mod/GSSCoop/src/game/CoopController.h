#pragma once
// runs one co-op session from the game thread tick
#include "ClientAuthority.h"
#include "ClientSaves.h"
#include "ClockShare.h"
#include "CustomerShare.h"
#include "EntityRegistry.h"
#include "HookRegistry.h"
#include "LocalPlayer.h"
#include "MainMenuButtons.h"
#include "NetStack.h"
#include "PauseGuard.h"
#include "MoneyShare.h"
#include "ShelfShare.h"
#include "StationLocks.h"
#include "PuppetManager.h"
#include "QueueNotifications.h"
#include "RemoteCheckout.h"
#include "SessionUi.h"
#include "UiBridge.h"
#include "WarehouseShare.h"
#include "core/Actions.h"
#include "core/Authority.h"
#include "core/Session.h"
#include "platform/Config.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace gsscoop::game
{

class CoopController
{
  public:
    // bridge must outlive the controller; the ImGui panel shares it
    CoopController(platform::Config config, UiBridge& bridge);
    ~CoopController();

    // safe from any thread, applied on the next tick
    void request_host_toggle() { m_host_requested = true; }
    void request_join_toggle() { m_join_requested = true; }

    // game thread only
    void tick();
    // Before the engine loads any map (menu, load game, reload). The old world is about to go.
    void on_load_map();
    // The game is closing. Says goodbye to peers and leaves the dying world alone.
    void on_game_quit();

    // hooks stay attached with or without a session
    HookRegistry& hooks() { return m_hooks; }
    EntityRegistry& entities() { return m_entities; }
    // Host: register what a client may ask for. Client: ask; `done` always runs (TimedOut without a session).
    core::ActionHost& action_host() { return m_action_host; }
    void request_action(core::ActionId action, core::NetId entity, core::Bytes args, core::ActionDone done);

  private:
    void handle_requests(double now);
    void handle_commands(double now);
    void handle_lobby(double now);
    void start(core::Role role, double now);
    // host_steam_id 0 joins JoinAddress over ENet, unless JoinAddress is steam:<id>
    void start_client(std::uint64_t host_steam_id, double now);
    bool begin_session(core::Role role, core::Transport* transport, const std::string& error, double now);
    void stop(std::string_view reason);
    void update_ui(double now);
    void handle_menu(double now);
    // queues the lobby of a Steam friend who is hosting; false if none is
    bool find_hosting_friend(double now);
    // a save is loaded and the player exists: not the main menu and not mid-load
    bool in_game_world(double now);
    void pump_network(double now);
    void apply(const core::SessionEvent& event, double now);
    void send_local_pose(double now);
    void sync_entities(double now);
    void check_join_deadline(double now);
    std::string host_address() const;

    platform::Config m_config;
    core::SuppressMode m_suppress_mode{core::SuppressMode::Off};
    ClientAuthority m_authority;  // before m_hooks: its block callbacks must outlive the hooks
    StationLocks m_locks;         // same
    RemoteCheckout m_checkout;    // same
    PauseGuard m_pause;           // same
    SessionUi m_ui;               // same, for the overlay's draw hook
    HookRegistry m_hooks;
    NetStack m_net;  // before m_session, which holds a reference to its transport
    core::Transport* m_transport{};
    std::unique_ptr<core::Session> m_session;
    LocalPlayer m_local;
    PuppetManager m_puppets;
    EntityRegistry m_entities;
    MoneyShare m_money;
    ClockShare m_clock;
    ShelfShare m_shelves;
    WarehouseShare m_warehouse;
    CustomerShare m_customers;
    QueueNotifications m_notifications;  // client
    core::ActionHost m_action_host;
    core::ActionClient m_action_client;
    ClientSaves m_client_saves;
    std::string m_session_map;
    std::string m_join_label;                      // shown while joining: an address or "over Steam"
    std::optional<std::uint64_t> m_pending_lobby;  // invite accepted with no map loaded yet
    MainMenuButtons m_menu;
    bool m_pending_host{};       // Host co-op pressed in the menu; hosts once the save is loaded
    bool m_pending_join{};       // Join co-op pressed in the menu without an invite (ENet)
    bool m_invite_when_hosting{};
    bool m_loading_for_invite{};  // ran Continue for a pending invite; cleared when the join starts
    double m_next_send{};
    double m_join_deadline{};  // client only, until the host welcomes us
    bool m_quitting{};
    std::atomic<bool> m_host_requested{false};
    std::atomic<bool> m_join_requested{false};
};

} // namespace gsscoop::game
