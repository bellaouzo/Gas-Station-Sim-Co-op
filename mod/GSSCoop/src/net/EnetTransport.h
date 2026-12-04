#pragma once
// all ENet I/O runs on its own thread. start_*/stop/poll stay on one owner thread (the game thread),
// send/disconnect only enqueue so any thread can call them
#include "core/Transport.h"
#include "core/Types.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::net
{

class EnetTransport final : public core::Transport
{
  public:
    EnetTransport();
    ~EnetTransport() override; // calls stop()

    EnetTransport(const EnetTransport&) = delete;
    EnetTransport& operator=(const EnetTransport&) = delete;

    // listens on all interfaces and stops any previous session
    bool start_host(std::uint16_t port, int max_clients, std::string& error);

    // host is a hostname or IPv4; Connected/Disconnected comes back through poll(). A name is looked up
    // on the network thread, and one that can't be found gives a lost Disconnected with a reason.
    // A host that doesn't answer within connect_timeout gives a lost Disconnected.
    bool start_client(const std::string& host, std::uint16_t port, std::string& error,
                      std::chrono::milliseconds connect_timeout = k_connect_timeout);

    static constexpr std::chrono::milliseconds k_connect_timeout{5000};
    // ENet's default of 32 MiB lets a peer make us allocate that much for one packet. Our largest
    // message, a world chunk, is about 60 KB.
    static constexpr std::size_t k_max_packet_size = 256 * 1024;

    // disconnects peers with a bounded wait, then joins the thread. safe to call twice
    void stop() override;

    bool running() const override { return m_running.load(); }

    void send(core::PeerId peer, core::Bytes data, core::Channel channel) override;
    void disconnect(core::PeerId peer) override;

    std::vector<core::TransportEvent> poll() override;

    // last value the network thread copied, so it can lag by one service loop
    std::optional<int> round_trip_ms(core::PeerId peer) const override;
    std::uint64_t send_failures() const override;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::atomic<bool> m_running{false};
};

} // namespace gsscoop::net
