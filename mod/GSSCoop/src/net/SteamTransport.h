#pragma once
// Steam P2P sockets as a core::Transport. Steam does the I/O on its own threads; every method here,
// send() and disconnect() included, belongs to the game thread.
#include "core/Transport.h"
#include "core/Types.h"
#include "platform/steam/SteamTypes.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace gsscoop::platform
{
class SteamCallbacks;
class SteamNetworking;
struct NetMessage;
} // namespace gsscoop::platform

namespace gsscoop::net
{

struct StatusChange
{
    platform::steam::HSteamNetConnection conn{};
    platform::steam::HSteamListenSocket listen_socket{};
    platform::steam::ConnectionState state{};
    int end_reason{};
    std::string debug;

    static StatusChange from(const platform::steam::ConnectionStatusChanged& status);
};

class SteamTransport final : public core::Transport
{
  public:
    // callbacks may be null, in which case status changes only arrive through on_status_changed()
    SteamTransport(platform::SteamNetworking& net, platform::SteamCallbacks* callbacks);
    ~SteamTransport() override; // calls stop()

    SteamTransport(const SteamTransport&) = delete;
    SteamTransport& operator=(const SteamTransport&) = delete;

    static constexpr std::chrono::milliseconds k_connect_timeout{15000};
    // close reason on every connection we end on purpose, so the other side can tell it from a drop
    static constexpr int k_goodbye = platform::steam::k_end_app_min + 1;
    static constexpr int k_send_failed = platform::steam::k_end_app_min + 2;
    static constexpr int k_virtual_port = 0;

    // called on the game thread for problems the log should show
    void set_warn(std::function<void(const std::string&)> warn) { m_warn = std::move(warn); }

    bool start_host(std::string& error);
    // Connected/Disconnected come back through poll(); no answer within connect_timeout gives a lost Disconnected
    bool start_client(std::uint64_t host_steam_id, std::string& error,
                      std::chrono::milliseconds connect_timeout = k_connect_timeout);

    void send(core::PeerId peer, core::Bytes data, core::Channel channel) override;
    void disconnect(core::PeerId peer) override;
    std::vector<core::TransportEvent> poll() override;
    void stop() override;
    bool running() const override { return m_running; }
    std::optional<int> round_trip_ms(core::PeerId peer) const override;
    void flush() override { flush_sends(); }
    std::uint64_t send_failures() const override { return m_send_failures; }

    void on_status_changed(const StatusChange& change);

    // Steam's explanation of the last connection that dropped or failed, for the log
    const std::string& last_close_reason() const { return m_last_close; }

  private:
    void subscribe();
    void close_peer(core::PeerId peer, int reason, const char* debug, bool lost);
    void flush_sends();
    void drop_failed();
    void on_host_status(const StatusChange& change);
    void on_client_status(const StatusChange& change);
    void accept_incoming(platform::steam::HSteamNetConnection conn);
    void promote(platform::steam::HSteamNetConnection conn);
    void closed_remotely(const StatusChange& change);
    bool is_peer(core::PeerId peer) const;
    void check_connect_deadline();
    void pull_messages();
    void deliver(platform::NetMessage& message);
    void push(core::TransportEvent::Kind kind, core::PeerId peer, core::Bytes data = {}, bool lost = false);

    platform::SteamNetworking& m_net;
    platform::SteamCallbacks* m_callbacks;
    int m_listen_handle{};

    bool m_running{};
    bool m_hosting{};
    platform::steam::HSteamListenSocket m_listen_socket{};
    platform::steam::HSteamNetPollGroup m_poll_group{};
    std::unordered_set<platform::steam::HSteamNetConnection> m_pending; // accepted, not yet connected
    std::unordered_set<platform::steam::HSteamNetConnection> m_peers;

    platform::steam::HSteamNetConnection m_server{}; // client only
    bool m_connecting{};
    std::chrono::steady_clock::time_point m_connect_deadline;

    // Sends are Nagled so one tick's messages share packets, then flushed once at the next poll.
    std::unordered_set<platform::steam::HSteamNetConnection> m_unflushed;
    // A reliable send failed; closed at the end of the next poll, never from inside send().
    std::unordered_set<platform::steam::HSteamNetConnection> m_failed;

    std::vector<core::TransportEvent> m_events;
    std::string m_last_close;
    std::uint64_t m_send_failures{};
    std::function<void(const std::string&)> m_warn;
};

} // namespace gsscoop::net
