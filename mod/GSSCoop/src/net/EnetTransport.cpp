#include "EnetThread.h"

#include <algorithm>
#include <format>
#include <utility>

namespace gsscoop::net
{

EnetTransport::EnetTransport() : m_impl(std::make_unique<Impl>()) {}

EnetTransport::~EnetTransport()
{
    stop();
}

namespace
{

// released by stop()
bool begin_session(bool& enet_ref, std::string& error)
{
    if (!enet_acquire())
    {
        error = "enet_initialize failed";
        return false;
    }
    enet_ref = true;
    return true;
}

} // namespace

bool EnetTransport::start_host(std::uint16_t port, int max_clients, std::string& error)
{
    stop();
    if (!begin_session(m_impl->enet_ref, error))
    {
        return false;
    }
    ENetAddress address{};
    address.host = ENET_HOST_ANY;
    address.port = port;
    const auto peer_count =
        static_cast<std::size_t>(std::clamp(max_clients, 1, static_cast<int>(ENET_PROTOCOL_MAXIMUM_PEER_ID)));
    ENetHost* host = enet_host_create(&address, peer_count, core::k_channel_count, 0, 0);
    if (host == nullptr)
    {
        error = std::format("could not listen on UDP port {} (already in use?)", port);
        stop();
        return false;
    }
    host->maximumPacketSize = k_max_packet_size;
    if (!m_impl->launch(host, m_running, error))
    {
        stop();
        return false;
    }
    return true;
}

bool EnetTransport::start_client(const std::string& host_name, std::uint16_t port, std::string& error,
                                 std::chrono::milliseconds connect_timeout)
{
    stop();
    if (!begin_session(m_impl->enet_ref, error))
    {
        return false;
    }
    if (host_name.empty())
    {
        error = "no host address given";
        stop();
        return false;
    }
    Impl& impl = *m_impl;
    impl.host = enet_host_create(nullptr, 1, core::k_channel_count, 0, 0);
    if (impl.host == nullptr)
    {
        error = "could not create the client socket";
        stop();
        return false;
    }
    impl.host->maximumPacketSize = k_max_packet_size;
    // An IPv4 address needs no lookup; a name is looked up on the network thread.
    ENetAddress address{};
    if (enet_address_set_host_ip(&address, host_name.c_str()) == 0)
    {
        address.port = port;
        if (!impl.connect(address))
        {
            enet_host_destroy(std::exchange(impl.host, nullptr));
            error = "could not create the client connection";
            stop();
            return false;
        }
    }
    else
    {
        impl.lookup_name = host_name;
        impl.lookup_port = port;
    }
    impl.connect_deadline = std::chrono::steady_clock::now() + connect_timeout;
    if (!impl.launch(impl.host, m_running, error))
    {
        stop();
        return false;
    }
    return true;
}

void EnetTransport::stop()
{
    Impl& impl = *m_impl;
    m_running = false; // send()/disconnect() drop from here on
    if (impl.thread.joinable())
    {
        impl.quit = true;
        impl.thread.join(); // the thread disconnects peers, then destroys the host
    }
    impl.clear_queues();
    if (impl.enet_ref)
    {
        impl.enet_ref = false;
        enet_release();
    }
}

void EnetTransport::send(core::PeerId peer, core::Bytes data, core::Channel channel)
{
    std::lock_guard lock(m_impl->out_mutex);
    if (m_running.load())
    {
        m_impl->outgoing.push_back(Impl::Command{Impl::Command::Kind::Send, peer, std::move(data), channel});
    }
}

void EnetTransport::disconnect(core::PeerId peer)
{
    std::lock_guard lock(m_impl->out_mutex);
    if (m_running.load())
    {
        m_impl->outgoing.push_back(Impl::Command{Impl::Command::Kind::Disconnect, peer, {}, core::Channel::Reliable});
    }
}

std::vector<core::TransportEvent> EnetTransport::poll()
{
    std::vector<core::TransportEvent> events;
    std::lock_guard lock(m_impl->in_mutex);
    events.swap(m_impl->incoming);
    return events;
}

std::uint64_t EnetTransport::send_failures() const
{
    return m_impl->send_failures.load();
}

std::optional<int> EnetTransport::round_trip_ms(core::PeerId peer) const
{
    std::lock_guard lock(m_impl->rtt_mutex);
    const auto it = m_impl->rtt.find(peer);
    if (it == m_impl->rtt.end())
    {
        return std::nullopt;
    }
    return it->second;
}

} // namespace gsscoop::net
