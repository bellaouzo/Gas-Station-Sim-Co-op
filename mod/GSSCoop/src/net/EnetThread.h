#pragma once
// The network thread behind EnetTransport: its queues, peers and service loop. Internal to net/.
#include "EnetTransport.h"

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

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gsscoop::net
{

// enet_initialize/deinitialize are process-global and several transports may coexist
bool enet_acquire();
void enet_release();

struct EnetTransport::Impl
{
    struct Command
    {
        enum class Kind
        {
            Send,
            Disconnect,
        };

        Kind kind{};
        core::PeerId peer{};
        core::Bytes data;
        core::Channel channel{};
    };

    // shared with the network thread, guarded by the mutexes
    std::mutex out_mutex;
    std::vector<Command> outgoing;
    std::mutex in_mutex;
    std::vector<core::TransportEvent> incoming;
    std::atomic<bool> quit{false};
    std::atomic<std::uint64_t> send_failures{0};
    mutable std::mutex rtt_mutex;
    std::unordered_map<core::PeerId, int> rtt; // connected peers only

    // network thread only, set up before it starts
    ENetHost* host{};
    std::unordered_map<core::PeerId, ENetPeer*> peers;
    std::unordered_set<core::PeerId> closing; // we asked these to disconnect
    core::PeerId next_id{1};                  // never reset, so stale ids from an old session can't hit a new peer
    core::PeerId connecting{};                // client only, until the host answers
    std::chrono::steady_clock::time_point connect_deadline;
    std::string lookup_name; // client only: a host name the thread looks up before connecting
    enet_uint16 lookup_port{};
    std::chrono::steady_clock::time_point next_rtt_publish;

    std::thread thread;
    bool enet_ref{};

    core::PeerId register_peer(ENetPeer* peer);
    bool connect(const ENetAddress& address);
    void look_up_and_connect();
    void push(core::TransportEvent::Kind kind, core::PeerId peer, core::Bytes data = {}, bool lost = false,
              std::string reason = {});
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

} // namespace gsscoop::net
