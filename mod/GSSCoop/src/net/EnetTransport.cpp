#include "net/EnetTransport.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// ENet's CMake only links these for MinGW, not MSVC
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "winmm.lib")
#endif

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <enet/enet.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <mutex>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace gsscoop::net
{
namespace
{

using core::Bytes;
using core::Channel;
using core::PeerId;
using core::TransportEvent;

constexpr enet_uint32 k_service_timeout_ms = 5;
constexpr auto k_shutdown_budget = std::chrono::milliseconds(300);
// A pulled cable or crashed game is noticed after 5 to 10 s instead of ENet's 30.
constexpr enet_uint32 k_peer_timeout_min_ms = 5000;
constexpr enet_uint32 k_peer_timeout_max_ms = 10000;
// Sent with every disconnect we start, so the other side can tell a goodbye from a timeout.
constexpr enet_uint32 k_goodbye = 1;
constexpr enet_uint8 k_reliable_channel = 0;
constexpr enet_uint8 k_unreliable_channel = 1;
static_assert(core::k_channel_count == 2, "channel mapping below assumes two channels");

// enet_initialize/deinitialize are process-global and several transports may coexist
std::mutex g_init_mutex;
int g_init_count = 0;

bool enet_acquire()
{
    std::lock_guard lock(g_init_mutex);
    if (g_init_count == 0 && enet_initialize() != 0)
    {
        return false;
    }
    ++g_init_count;
    return true;
}

void enet_release()
{
    std::lock_guard lock(g_init_mutex);
    if (g_init_count > 0 && --g_init_count == 0)
    {
        enet_deinitialize();
    }
}

PeerId id_of(const ENetPeer* peer)
{
    return static_cast<PeerId>(reinterpret_cast<std::uintptr_t>(peer->data));
}

struct Command
{
    enum class Kind
    {
        Send,
        Disconnect,
    };

    Kind kind{};
    PeerId peer{};
    Bytes data;
    Channel channel{};
};

} // namespace

struct EnetTransport::Impl
{
    // shared with the network thread, guarded by the mutexes
    std::mutex out_mutex;
    std::vector<Command> outgoing;
    std::mutex in_mutex;
    std::vector<TransportEvent> incoming;
    std::atomic<bool> quit{false};
    mutable std::mutex rtt_mutex;
    std::unordered_map<PeerId, int> rtt;  // connected peers only

    // network thread only, set up before it starts
    ENetHost* host{};
    std::unordered_map<PeerId, ENetPeer*> peers;
    std::unordered_set<PeerId> closing;  // we asked these to disconnect
    PeerId next_id{1};  // never reset, so stale ids from an old session can't hit a new peer
    PeerId connecting{};  // client only, until the host answers
    std::chrono::steady_clock::time_point connect_deadline;

    std::thread thread;
    bool enet_ref{};

    PeerId register_peer(ENetPeer* peer);
    void push(TransportEvent::Kind kind, PeerId peer, Bytes data = {}, bool lost = false);
    void run();
    void check_connect_deadline();
    void drain_outgoing();
    void publish_rtt();
    void execute(const Command& cmd);
    void handle(const ENetEvent& event);
    void shutdown();
    void clear_queues();
    bool launch(ENetHost* new_host, std::atomic<bool>& running, std::string& error);
};

PeerId EnetTransport::Impl::register_peer(ENetPeer* peer)
{
    const PeerId id = next_id++;
    peer->data = reinterpret_cast<void*>(static_cast<std::uintptr_t>(id));
    peers[id] = peer;
    enet_peer_timeout(peer, 0, k_peer_timeout_min_ms, k_peer_timeout_max_ms);
    return id;
}

void EnetTransport::Impl::push(TransportEvent::Kind kind, PeerId peer, Bytes data, bool lost)
{
    std::lock_guard lock(in_mutex);
    incoming.push_back(TransportEvent{kind, peer, std::move(data), lost});
}

void EnetTransport::Impl::run()
{
    while (!quit.load())
    {
        drain_outgoing();
        ENetEvent event;
        int result = enet_host_service(host, &event, k_service_timeout_ms);
        if (result < 0)
        {
            // Don't spin on a socket error. A closed port on the target answers with one.
            std::this_thread::sleep_for(std::chrono::milliseconds(k_service_timeout_ms));
        }
        while (result > 0)
        {
            handle(event);
            result = enet_host_check_events(host, &event);
        }
        check_connect_deadline();
        publish_rtt();
    }
    shutdown();
}

void EnetTransport::Impl::publish_rtt()
{
    std::lock_guard lock(rtt_mutex);
    rtt.clear();
    for (const auto& [id, peer] : peers)
    {
        if (peer->state == ENET_PEER_STATE_CONNECTED)
        {
            rtt[id] = static_cast<int>(peer->roundTripTime);
        }
    }
}

void EnetTransport::Impl::check_connect_deadline()
{
    if (connecting == 0 || std::chrono::steady_clock::now() < connect_deadline)
    {
        return;
    }
    const PeerId id = std::exchange(connecting, PeerId{});
    const auto it = peers.find(id);
    if (it == peers.end())
    {
        return;
    }
    it->second->data = nullptr;
    enet_peer_reset(it->second);
    peers.erase(it);
    push(TransportEvent::Kind::Disconnected, id, {}, true);
}

void EnetTransport::Impl::drain_outgoing()
{
    std::vector<Command> batch;
    {
        std::lock_guard lock(out_mutex);
        batch.swap(outgoing);
    }
    for (const auto& cmd : batch)
    {
        execute(cmd);
    }
}

void EnetTransport::Impl::execute(const Command& cmd)
{
    const auto it = peers.find(cmd.peer);
    if (it == peers.end())
    {
        return;  // peer already gone
    }
    if (cmd.kind == Command::Kind::Disconnect)
    {
        closing.insert(cmd.peer);
        enet_peer_disconnect_later(it->second, k_goodbye);  // flushes queued packets (e.g. a Reject) first
        return;
    }
    const bool reliable = cmd.channel == Channel::Reliable;
    ENetPacket* packet =
        enet_packet_create(cmd.data.data(), cmd.data.size(), reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
    if (packet == nullptr)
    {
        return;
    }
    if (enet_peer_send(it->second, reliable ? k_reliable_channel : k_unreliable_channel, packet) < 0)
    {
        enet_packet_destroy(packet);  // not connected or too large
    }
}

void EnetTransport::Impl::handle(const ENetEvent& event)
{
    using Kind = TransportEvent::Kind;
    switch (event.type)
    {
    case ENET_EVENT_TYPE_CONNECT: {
        PeerId id = id_of(event.peer);
        const auto it = peers.find(id);
        if (id == 0 || it == peers.end() || it->second != event.peer)
        {
            id = register_peer(event.peer);  // incoming client (outgoing peers are registered at connect)
        }
        if (id == connecting)
        {
            connecting = 0;
        }
        push(Kind::Connected, id);
        break;
    }
    case ENET_EVENT_TYPE_RECEIVE: {
        const PeerId id = id_of(event.peer);
        Bytes data(event.packet->data, event.packet->data + event.packet->dataLength);
        enet_packet_destroy(event.packet);
        if (id != 0)
        {
            push(Kind::Received, id, std::move(data));
        }
        break;
    }
    case ENET_EVENT_TYPE_DISCONNECT: {
        const PeerId id = id_of(event.peer);
        event.peer->data = nullptr;  // ENet never clears it and reuses peer slots
        if (id == connecting)
        {
            connecting = 0;
        }
        // ENet reports 0 both for a timeout and for a disconnect we started ourselves
        const bool we_closed = closing.erase(id) > 0;
        if (id != 0 && peers.erase(id) > 0)
        {
            push(Kind::Disconnected, id, {}, event.data != k_goodbye && !we_closed);
        }
        break;
    }
    default:
        break;
    }
}

void EnetTransport::Impl::shutdown()
{
    drain_outgoing();  // anything the game queued before stop() still goes out
    for (const auto& [id, peer] : peers)
    {
        enet_peer_disconnect_later(peer, k_goodbye);
    }
    // Peers that never finished connecting are reset on the spot, without an event.
    std::erase_if(peers, [](const auto& entry) { return entry.second->state == ENET_PEER_STATE_DISCONNECTED; });

    const auto deadline = std::chrono::steady_clock::now() + k_shutdown_budget;
    while (!peers.empty() && std::chrono::steady_clock::now() < deadline)
    {
        ENetEvent event;
        if (enet_host_service(host, &event, k_service_timeout_ms) > 0)
        {
            handle(event);
            if (event.type == ENET_EVENT_TYPE_CONNECT)
            {
                enet_peer_disconnect_later(event.peer, k_goodbye);  // late joiner during shutdown
            }
        }
    }
    for (const auto& [id, peer] : peers)
    {
        peer->data = nullptr;
        enet_peer_reset(peer);
    }
    peers.clear();
    closing.clear();
    connecting = 0;
    enet_host_destroy(host);
    host = nullptr;
}

void EnetTransport::Impl::clear_queues()
{
    {
        std::lock_guard lock(out_mutex);
        outgoing.clear();
    }
    {
        std::lock_guard lock(rtt_mutex);
        rtt.clear();
    }
    std::lock_guard lock(in_mutex);
    incoming.clear();
}

// on failure the host is destroyed and the caller still has to stop()
bool EnetTransport::Impl::launch(ENetHost* new_host, std::atomic<bool>& running, std::string& error)
{
    host = new_host;
    quit = false;
    clear_queues();
    running = true;
    try
    {
        thread = std::thread([this] { run(); });
    }
    catch (const std::system_error& e)
    {
        running = false;
        peers.clear();
        connecting = 0;
        enet_host_destroy(host);
        host = nullptr;
        error = std::format("could not start the network thread: {}", e.what());
        return false;
    }
    return true;
}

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
    const auto peer_count = static_cast<std::size_t>(std::clamp(max_clients, 1, static_cast<int>(ENET_PROTOCOL_MAXIMUM_PEER_ID)));
    ENetHost* host = enet_host_create(&address, peer_count, core::k_channel_count, 0, 0);
    if (host == nullptr)
    {
        error = std::format("could not listen on UDP port {} (already in use?)", port);
        stop();
        return false;
    }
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
    ENetAddress address{};
    if (host_name.empty() || enet_address_set_host(&address, host_name.c_str()) != 0)
    {
        error = std::format("could not resolve host '{}'", host_name);
        stop();
        return false;
    }
    address.port = port;
    ENetHost* host = enet_host_create(nullptr, 1, core::k_channel_count, 0, 0);
    ENetPeer* peer = host != nullptr ? enet_host_connect(host, &address, core::k_channel_count, 0) : nullptr;
    if (peer == nullptr)
    {
        if (host != nullptr)
        {
            enet_host_destroy(host);
        }
        error = "could not create the client socket";
        stop();
        return false;
    }
    m_impl->connecting = m_impl->register_peer(peer);
    m_impl->connect_deadline = std::chrono::steady_clock::now() + connect_timeout;
    if (!m_impl->launch(host, m_running, error))
    {
        stop();
        return false;
    }
    return true;
}

void EnetTransport::stop()
{
    Impl& impl = *m_impl;
    m_running = false;  // send()/disconnect() drop from here on
    if (impl.thread.joinable())
    {
        impl.quit = true;
        impl.thread.join();  // the thread disconnects peers, then destroys the host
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
        m_impl->outgoing.push_back(Command{Command::Kind::Send, peer, std::move(data), channel});
    }
}

void EnetTransport::disconnect(core::PeerId peer)
{
    std::lock_guard lock(m_impl->out_mutex);
    if (m_running.load())
    {
        m_impl->outgoing.push_back(Command{Command::Kind::Disconnect, peer, {}, Channel::Reliable});
    }
}

std::vector<core::TransportEvent> EnetTransport::poll()
{
    std::vector<core::TransportEvent> events;
    std::lock_guard lock(m_impl->in_mutex);
    events.swap(m_impl->incoming);
    return events;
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
