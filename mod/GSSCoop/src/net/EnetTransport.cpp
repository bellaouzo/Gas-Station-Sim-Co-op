#include "net/EnetTransport.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// ENet's CMake only links these for MinGW; MSVC consumers must bring them in themselves.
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
constexpr enet_uint8 k_reliable_channel = 0;
constexpr enet_uint8 k_unreliable_channel = 1;
static_assert(core::k_channel_count == 2, "channel mapping below assumes two channels");

// enet_initialize/enet_deinitialize are process-global; several transports may coexist.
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
    // Shared between the owner thread and the network thread (guarded).
    std::mutex out_mutex;
    std::vector<Command> outgoing;
    std::mutex in_mutex;
    std::vector<TransportEvent> incoming;
    std::atomic<bool> quit{false};

    // Network thread only (the owner thread sets these up before the thread starts).
    ENetHost* host{};
    std::unordered_map<PeerId, ENetPeer*> peers;
    PeerId next_id{1};  // never reset, so stale ids from an old session can't hit a new peer

    // Owner thread only.
    std::thread thread;
    bool enet_ref{};

    PeerId register_peer(ENetPeer* peer);
    void push(TransportEvent::Kind kind, PeerId peer, Bytes data = {});
    void run();
    void drain_outgoing();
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
    return id;
}

void EnetTransport::Impl::push(TransportEvent::Kind kind, PeerId peer, Bytes data)
{
    std::lock_guard lock(in_mutex);
    incoming.push_back(TransportEvent{kind, peer, std::move(data)});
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
            std::this_thread::sleep_for(std::chrono::milliseconds(k_service_timeout_ms));  // socket error: don't spin
            continue;
        }
        while (result > 0)
        {
            handle(event);
            result = enet_host_check_events(host, &event);
        }
    }
    shutdown();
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
        return;  // peer already gone: drop silently
    }
    if (cmd.kind == Command::Kind::Disconnect)
    {
        enet_peer_disconnect_later(it->second, 0);  // flushes queued packets (e.g. a Reject) first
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
        enet_packet_destroy(packet);  // not connected (yet/anymore) or too large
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
        if (id != 0 && peers.erase(id) > 0)
        {
            push(Kind::Disconnected, id);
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
        enet_peer_disconnect_later(peer, 0);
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
                enet_peer_disconnect_later(event.peer, 0);  // late joiner during shutdown
            }
        }
    }
    for (const auto& [id, peer] : peers)
    {
        peer->data = nullptr;
        enet_peer_reset(peer);
    }
    peers.clear();
    enet_host_destroy(host);
    host = nullptr;
}

void EnetTransport::Impl::clear_queues()
{
    {
        std::lock_guard lock(out_mutex);
        outgoing.clear();
    }
    std::lock_guard lock(in_mutex);
    incoming.clear();
}

// Hands the host to a new network thread. On failure the host is destroyed; the caller calls stop().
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

// Takes a process-wide ENet reference for this session (released by stop()).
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

bool EnetTransport::start_client(const std::string& host_name, std::uint16_t port, std::string& error)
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
    m_impl->register_peer(peer);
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

} // namespace gsscoop::net
