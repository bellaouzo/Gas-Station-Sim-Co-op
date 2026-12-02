#pragma once
// runs one co-op session from the game thread tick
#include "ClientAuthority.h"
#include "ClockShare.h"
#include "EntityRegistry.h"
#include "HookRegistry.h"
#include "LocalPlayer.h"
#include "MoneyShare.h"
#include "ShelfShare.h"
#include "StationLocks.h"
#include "PuppetManager.h"
#include "WarehouseShare.h"
#include "core/Authority.h"
#include "core/Session.h"
#include "net/EnetTransport.h"
#include "platform/Config.h"
#include "platform/SaveGuard.h"

#include <atomic>
#include <memory>
#include <optional>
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

    // hooks stay attached with or without a session
    HookRegistry& hooks() { return m_hooks; }
    EntityRegistry& entities() { return m_entities; }

  private:
    void handle_requests(double now);
    void start(core::Role role, double now);
    void stop(std::string_view reason);
    void pump_network(double now);
    void apply(const core::SessionEvent& event, double now);
    void send_local_pose(double now);
    void sync_entities(double now);
    bool protect_saves();
    void restore_saves(std::string_view when);

    platform::Config m_config;
    core::SuppressMode m_suppress_mode{core::SuppressMode::Off};
    ClientAuthority m_authority;  // before m_hooks: its block callbacks must outlive the hooks
    StationLocks m_locks;         // same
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
    std::optional<platform::SaveGuard> m_saves;  // set when the save folder is known
    std::string m_session_map;
    double m_next_send{};
    std::atomic<bool> m_host_requested{false};
    std::atomic<bool> m_join_requested{false};
};

} // namespace gsscoop::game
