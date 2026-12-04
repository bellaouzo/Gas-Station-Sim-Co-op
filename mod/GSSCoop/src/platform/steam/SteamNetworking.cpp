#include "SteamNetworking.h"

#include "SteamApi.h"
#include "SteamFns.h"

#include <array>
#include <cstring>

namespace gsscoop::platform
{
namespace
{

using namespace steam;

constexpr int k_receive_batch = 64;

using SocketOptions = std::array<ConfigValue, 3>;

// Every socket gets our status callback, a fixed timeout and a larger send buffer, whatever the game set globally.
SocketOptions socket_options(StatusFn on_status)
{
    SocketOptions options{};
    options[0].value = k_config_callback_connection_status_changed;
    options[0].data_type = k_config_type_ptr;
    options[0].ptr = reinterpret_cast<void*>(on_status);
    options[1].value = k_config_timeout_connected;
    options[1].data_type = k_config_type_int32;
    options[1].i32 = k_connected_timeout_ms;
    options[2].value = k_config_send_buffer_size;
    options[2].data_type = k_config_type_int32;
    options[2].i32 = k_send_buffer_bytes;
    return options;
}

template <class Receive> void receive_all(Receive receive, std::vector<NetMessage>& out)
{
    NetworkingMessage* batch[k_receive_batch];
    int count = k_receive_batch;
    while (count == k_receive_batch)
    {
        count = receive(batch, k_receive_batch);
        for (int i = 0; i < count; ++i)
        {
            const auto* bytes = static_cast<const std::uint8_t*>(batch[i]->data);
            const auto size = static_cast<std::size_t>(batch[i]->size > 0 ? batch[i]->size : 0);
            out.push_back(NetMessage{batch[i]->conn, std::vector<std::uint8_t>(bytes, bytes + size)});
            fns().release_message(batch[i]);
        }
    }
}

class RealSteamNetworking final : public SteamNetworking
{
  public:
    HSteamListenSocket listen_p2p(int virtual_port, StatusFn on_status) override
    {
        if (!available())
        {
            return k_invalid_listen_socket;
        }
        const SocketOptions options = socket_options(on_status);
        return fns().listen_p2p(sockets(), virtual_port, static_cast<int>(options.size()), options.data());
    }

    HSteamNetConnection connect_p2p(std::uint64_t steam_id, int virtual_port, StatusFn on_status) override
    {
        if (!available())
        {
            return k_invalid_connection;
        }
        NetworkingIdentity identity;
        std::memset(&identity, 0, sizeof(identity));
        fns().identity_set_steam_id(&identity, steam_id);
        const SocketOptions options = socket_options(on_status);
        return fns().connect_p2p(sockets(), &identity, virtual_port, static_cast<int>(options.size()), options.data());
    }

    HSteamNetPollGroup create_poll_group() override
    {
        return available() ? fns().create_poll_group(sockets()) : k_invalid_poll_group;
    }

    bool accept(HSteamNetConnection conn) override
    {
        return available() && fns().accept(sockets(), conn) == k_result_ok;
    }

    bool set_poll_group(HSteamNetConnection conn, HSteamNetPollGroup group) override
    {
        return available() && fns().set_poll_group(sockets(), conn, group);
    }

    bool send(HSteamNetConnection conn, const void* data, std::uint32_t size, int flags) override
    {
        return available() && fns().send(sockets(), conn, data, size, flags, nullptr) == k_result_ok;
    }

    void flush(HSteamNetConnection conn) override
    {
        if (available())
        {
            fns().flush(sockets(), conn);
        }
    }

    void close(HSteamNetConnection conn, int reason, const char* debug, bool linger) override
    {
        if (available())
        {
            fns().close(sockets(), conn, reason, debug, linger);
        }
    }

    void close_listen_socket(HSteamListenSocket socket) override
    {
        if (available())
        {
            fns().close_listen_socket(sockets(), socket);
        }
    }

    void destroy_poll_group(HSteamNetPollGroup group) override
    {
        if (available())
        {
            fns().destroy_poll_group(sockets(), group);
        }
    }

    void receive_on_poll_group(HSteamNetPollGroup group, std::vector<NetMessage>& out) override
    {
        if (available())
        {
            receive_all([&](NetworkingMessage** batch,
                            int max) { return fns().receive_on_poll_group(sockets(), group, batch, max); },
                        out);
        }
    }

    void receive_on_connection(HSteamNetConnection conn, std::vector<NetMessage>& out) override
    {
        if (available())
        {
            receive_all([&](NetworkingMessage** batch,
                            int max) { return fns().receive_on_connection(sockets(), conn, batch, max); },
                        out);
        }
    }

    std::optional<int> ping_ms(HSteamNetConnection conn) override
    {
        ConnectionRealTimeStatus status{};
        if (!available() || fns().real_time_status(sockets(), conn, &status, 0, nullptr) != k_result_ok ||
            status.ping < 0)
        {
            return std::nullopt;
        }
        return status.ping;
    }

    void run_callbacks() override
    {
        if (available())
        {
            fns().run_socket_callbacks(sockets());
        }
    }

  private:
    static void* sockets() { return interfaces().sockets; }
};

} // namespace

SteamNetworking& steam_networking()
{
    static RealSteamNetworking instance;
    return instance;
}

} // namespace gsscoop::platform
