#pragma once
// Orchestrates one co-op session on the game thread:
//   keybinds (any thread) -> atomic requests -> tick() -> transport/session -> puppets.
#include "LocalPlayer.h"
#include "PuppetManager.h"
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

    // Safe from any thread (UE4SS keybind thread). Applied on the next tick.
    void request_host_toggle() { m_host_requested = true; }
    void request_join_toggle() { m_join_requested = true; }

    // Game thread only (EngineTick hook).
    void tick();

  private:
    void handle_requests(double now);
    void start(core::Role role, double now);
    void stop(std::string_view reason);
    void pump_network(double now);
    void apply(const core::SessionEvent& event, double now);
    void send_local_pose(double now);

    platform::Config m_config;
    net::EnetTransport m_transport;
    std::unique_ptr<core::Session> m_session;
    LocalPlayer m_local;
    PuppetManager m_puppets;
    std::string m_session_map;
    double m_next_send{};
    std::atomic<bool> m_host_requested{false};
    std::atomic<bool> m_join_requested{false};
};

} // namespace gsscoop::game
