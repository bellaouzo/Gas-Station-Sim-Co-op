#include "EnetThread.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <system_error>
#include <utility>

namespace gsscoop::net
{
namespace
{

using core::Bytes;
using core::Channel;
using core::PeerId;
using core::TransportEvent;

std::mutex g_init_mutex;
int g_init_count = 0;

constexpr enet_uint32 k_service_timeout_ms = 1;
constexpr auto k_error_backoff = std::chrono::milliseconds(5);
constexpr auto k_shutdown_budget = std::chrono::milliseconds(300);
// A pulled cable or crashed game is noticed after 5 to 10 s instead of ENet's 30.
constexpr enet_uint32 k_peer_timeout_min_ms = 5000;
constexpr enet_uint32 k_peer_timeout_max_ms = 10000;
// Sent with every disconnect we start, so the other side can tell a goodbye from a timeout.
constexpr enet_uint32 k_goodbye = 1;
constexpr enet_uint8 k_reliable_channel = 0;
constexpr enet_uint8 k_unreliable_channel = 1;
constexpr auto k_rtt_publish_interval = std::chrono::milliseconds(250);
static_assert(core::k_channel_count == 2, "channel mapping below assumes two channels");

PeerId id_of(const ENetPeer* peer)
{
    return static_cast<PeerId>(reinterpret_cast<std::uintptr_t>(peer->data));
}

} // namespace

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

PeerId EnetTransport::Impl::register_peer(ENetPeer* peer)
{
    const PeerId id = next_id++;
    peer->data = reinterpret_cast<void*>(static_cast<std::uintptr_t>(id));
    peers[id] = peer;
    enet_peer_timeout(peer, 0, k_peer_timeout_min_ms, k_peer_timeout_max_ms);
    return id;
}

void EnetTransport::Impl::push(TransportEvent::Kind kind, PeerId peer, Bytes data, bool lost, std::string reason)
{
    std::lock_guard lock(in_mutex);
    incoming.push_back(TransportEvent{kind, peer, std::move(data), lost, std::move(reason)});
}

bool EnetTransport::Impl::connect(const ENetAddress& address)
{
    ENetPeer* peer = enet_host_connect(host, &address, core::k_channel_count, 0);
    if (peer == nullptr)
    {
        return false;
    }
    connecting = register_peer(peer);
    return true;
}

// A name lookup can block for seconds, so it runs here instead of on the caller's thread. stop() waits
// for one in progress.
void EnetTransport::Impl::look_up_and_connect()
{
    const std::string name = std::exchange(lookup_name, {});
    ENetAddress address{};
    std::string failure;
    if (enet_address_set_host(&address, name.c_str()) != 0)
    {
        failure = std::format("could not find host '{}'", name);
    }
    else
    {
        address.port = lookup_port;
        if (!connect(address))
        {
            failure = "could not create the client connection";
        }
    }
    if (!failure.empty())
    {
        push(TransportEvent::Kind::Disconnected, next_id++, {}, true, std::move(failure));
    }
}

void EnetTransport::Impl::run()
{
    if (!lookup_name.empty())
    {
        look_up_and_connect();
    }
    while (!quit.load())
    {
        drain_outgoing();
        ENetEvent event;
        int result = enet_host_service(host, &event, k_service_timeout_ms);
        if (result < 0)
        {
            // Don't spin on a socket error. A closed port on the target answers with one.
            std::this_thread::sleep_for(k_error_backoff);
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
    const auto now = std::chrono::steady_clock::now();
    if (now < next_rtt_publish)
    {
        return;
    }
    next_rtt_publish = now + k_rtt_publish_interval;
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
        send_failures += cmd.kind == Command::Kind::Send ? 1 : 0; // peer already gone
        return;
    }
    if (cmd.kind == Command::Kind::Disconnect)
    {
        closing.insert(cmd.peer);
        enet_peer_disconnect_later(it->second, k_goodbye); // flushes queued packets (e.g. a Reject) first
        return;
    }
    const bool reliable = cmd.channel == Channel::Reliable;
    // Without the fragment flag ENet sends an unreliable packet over the MTU as a reliable one.
    const enet_uint32 flags = reliable ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT;
    ENetPacket* packet = enet_packet_create(cmd.data.data(), cmd.data.size(), flags);
    if (packet == nullptr)
    {
        ++send_failures;
        return;
    }
    if (enet_peer_send(it->second, reliable ? k_reliable_channel : k_unreliable_channel, packet) < 0)
    {
        enet_packet_destroy(packet); // not connected or too large
        ++send_failures;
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
            id = register_peer(event.peer); // incoming client (outgoing peers are registered at connect)
        }
        if (id == connecting)
        {
            connecting = 0;
        }
        // ENet's throttle drops unreliable packets and shrinks the reliable window when the round trip
        // time jitters. This traffic is too small to congest a link, so it only added stutter.
        enet_peer_throttle_configure(event.peer, ENET_PEER_PACKET_THROTTLE_INTERVAL, ENET_PEER_PACKET_THROTTLE_SCALE,
                                     0);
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
        event.peer->data = nullptr; // ENet never clears it and reuses peer slots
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
    drain_outgoing(); // anything the game queued before stop() still goes out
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
                enet_peer_disconnect_later(event.peer, k_goodbye); // late joiner during shutdown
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
    lookup_name.clear();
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
        lookup_name.clear();
        enet_host_destroy(host);
        host = nullptr;
        error = std::format("could not start the network thread: {}", e.what());
        return false;
    }
    return true;
}

} // namespace gsscoop::net
