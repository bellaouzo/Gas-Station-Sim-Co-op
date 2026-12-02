#pragma once
// runs one co-op session from the game thread tick
#include "ClientAuthority.h"
#include "ClientSaves.h"
#include "ClockShare.h"
#include "CustomerShare.h"
#include "EntityRegistry.h"
#include "HookRegistry.h"
#include "LocalPlayer.h"
#include "MoneyShare.h"
#include "ShelfShare.h"
#include "StationLocks.h"
#include "PuppetManager.h"
#include "QueueNotifications.h"
#include "RemoteCheckout.h"
#include "WarehouseShare.h"
#include "core/Actions.h"
#include "core/Authority.h"
#include "core/Session.h"
#include "net/EnetTransport.h"
#include "platform/Config.h"

#include <atomic>
#include <memory>
#include <string>
#include <string_view>

namespace gsscoop::game
{

class CoopController
{
  public:
    explicit CoopController(platform::Config config);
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
    void start(core::Role role, double now);
    void stop(std::string_view reason);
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
    HookRegistry m_hooks;
    net::EnetTransport m_transport;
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
    double m_next_send{};
    double m_join_deadline{};  // client only, until the host welcomes us
    bool m_quitting{};
    std::atomic<bool> m_host_requested{false};
    std::atomic<bool> m_join_requested{false};
};

} // namespace gsscoop::game
