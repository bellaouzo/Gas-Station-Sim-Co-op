#pragma once
// ENet implementation of core::Transport. Owns a network thread that does all ENet I/O.
// Thread rules: start_*/stop/poll are called from ONE owner thread (the game thread);
// send/disconnect are safe from any thread (they only enqueue). No UE4SS includes here.
#include "core/Transport.h"
#include "core/Types.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gsscoop::net
{

class EnetTransport final : public core::Transport
{
  public:
    EnetTransport();
    ~EnetTransport() override;  // calls stop()

    EnetTransport(const EnetTransport&) = delete;
    EnetTransport& operator=(const EnetTransport&) = delete;

    // Listen on 0.0.0.0:port. Returns false and fills error on failure. Stops any previous session.
    bool start_host(std::uint16_t port, int max_clients, std::string& error);

    // Connect to host:port (hostname or IPv4). The Connected/Disconnected event arrives via poll().
    bool start_client(const std::string& host, std::uint16_t port, std::string& error);

    // Gracefully disconnects peers (bounded wait), stops and joins the thread. Idempotent.
    void stop();

    bool running() const { return m_running.load(); }

    void send(core::PeerId peer, core::Bytes data, core::Channel channel) override;
    void disconnect(core::PeerId peer) override;

    // Drain events received since the last call.
    std::vector<core::TransportEvent> poll();

  private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::atomic<bool> m_running{false};
};

} // namespace gsscoop::net
