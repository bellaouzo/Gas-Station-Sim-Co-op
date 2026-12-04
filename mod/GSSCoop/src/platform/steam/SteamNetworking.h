#pragma once
// ISteamNetworkingSockets behind an interface so SteamTransport can be tested without Steam
#include "SteamTypes.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace gsscoop::platform
{

struct NetMessage
{
    steam::HSteamNetConnection conn{};
    std::vector<std::uint8_t> data;
};

// A connected peer that stops answering this long is dropped (ProblemDetectedLocally). Steam's default is the
// same 10 s, but the game or Steam could change the global value.
inline constexpr int k_connected_timeout_ms = 10000;
// Steam's default is 512 KiB. A failed reliable send drops the peer, and a join keeps a world
// transfer in flight on top of the usual traffic.
inline constexpr int k_send_buffer_bytes = 2 * 1024 * 1024;

// Steam calls this for status changes on sockets made with it, from whichever thread runs Steam callbacks.
using StatusFn = void (*)(steam::ConnectionStatusChanged* status);

class SteamNetworking
{
  public:
    virtual ~SteamNetworking() = default;

    virtual steam::HSteamListenSocket listen_p2p(int virtual_port, StatusFn on_status) = 0;
    virtual steam::HSteamNetConnection connect_p2p(std::uint64_t steam_id, int virtual_port, StatusFn on_status) = 0;
    virtual steam::HSteamNetPollGroup create_poll_group() = 0;
    virtual bool accept(steam::HSteamNetConnection conn) = 0;
    virtual bool set_poll_group(steam::HSteamNetConnection conn, steam::HSteamNetPollGroup group) = 0;
    virtual bool send(steam::HSteamNetConnection conn, const void* data, std::uint32_t size, int flags) = 0;
    virtual void flush(steam::HSteamNetConnection conn) = 0;
    virtual void close(steam::HSteamNetConnection conn, int reason, const char* debug, bool linger) = 0;
    virtual void close_listen_socket(steam::HSteamListenSocket socket) = 0;
    virtual void destroy_poll_group(steam::HSteamNetPollGroup group) = 0;
    virtual void receive_on_poll_group(steam::HSteamNetPollGroup group, std::vector<NetMessage>& out) = 0;
    virtual void receive_on_connection(steam::HSteamNetConnection conn, std::vector<NetMessage>& out) = 0;
    virtual std::optional<int> ping_ms(steam::HSteamNetConnection conn) = 0;
    virtual void run_callbacks() = 0;
};

// The real one, backed by steam_api64.dll. Every call fails or does nothing while steam::available() is false.
SteamNetworking& steam_networking();

} // namespace gsscoop::platform
