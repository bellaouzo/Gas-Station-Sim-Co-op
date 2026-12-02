#pragma once
// all ENet I/O runs on its own thread. start_*/stop/poll stay on one owner thread (the game thread),
// send/disconnect only enqueue so any thread can call them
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

    // listens on all interfaces and stops any previous session
    bool start_host(std::uint16_t port, int max_clients, std::string& error);

    // host is a hostname or IPv4; Connected/Disconnected comes back through poll()
    bool start_client(const std::string& host, std::uint16_t port, std::string& error);

    // disconnects peers with a bounded wait, then joins the thread. safe to call twice
    void stop();

    bool running() const { return m_running.load(); }

    void send(core::PeerId peer, core::Bytes data, core::Channel channel) override;
    void disconnect(core::PeerId peer) override;

    std::vector<core::TransportEvent> poll();

  private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::atomic<bool> m_running{false};
};

} // namespace gsscoop::net
