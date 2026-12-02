#pragma once
// Steam runs callbacks on whichever thread calls SteamAPI_RunCallbacks, which is the engine's, not ours.
// Payloads are copied into a locked queue there; handlers only ever run inside drain() on the game thread.
#include "platform/SteamNetworking.h"
#include "platform/SteamTypes.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace gsscoop::platform
{

class SteamCallbacks
{
  public:
    using Handler = std::function<void(const void* payload)>;
    using ResultHandler = std::function<void(const void* payload, bool io_failure)>;

    SteamCallbacks();
    ~SteamCallbacks();  // calls shutdown()

    SteamCallbacks(const SteamCallbacks&) = delete;
    SteamCallbacks& operator=(const SteamCallbacks&) = delete;

    // Registration with Steam waits until steam::available(), so this may be called before Steam is up.
    // Returns a handle for unlisten().
    int listen(int callback_id, std::size_t payload_size, Handler handler);
    void unlisten(int handle);

    // false when Steam is unavailable or call is invalid; the handler then never runs
    bool await_result(steam::SteamApiCall call, int callback_id, std::size_t payload_size, ResultHandler handler);
    void cancel(steam::SteamApiCall call);

    template <class T> int listen(std::function<void(const T&)> handler);
    template <class T> bool await_result(steam::SteamApiCall call, std::function<void(const T&, bool)> handler);

    // Passed to Steam as the per-socket status callback. Delivers ConnectionStatusChanged through drain()
    // of the first SteamCallbacks still alive.
    static StatusFn status_hook();

    void drain();
    // unregisters everything from Steam and drops all handlers; the object stays inert afterwards
    void shutdown();

    // any thread; Steam's side of the queue, also used by tests
    void enqueue(int callback_id, steam::SteamApiCall call, bool io_failure, const void* payload, std::size_t size);

  private:
    class Slot;

    struct Pending
    {
        int callback_id{};
        steam::SteamApiCall call{};
        bool io_failure{};
        std::vector<std::uint8_t> payload;
    };

    struct Listener
    {
        int handle{};
        int callback_id{};
        Handler handler;
    };

    struct Awaiting
    {
        std::unique_ptr<Slot> slot;
        ResultHandler handler;
    };

    void register_pending();
    void deliver(const Pending& pending);
    void deliver_result(const Pending& pending);

    std::mutex m_mutex;
    std::vector<Pending> m_queue;  // guarded by m_mutex
    bool m_closed{};               // guarded by m_mutex

    std::unordered_map<int, std::unique_ptr<Slot>> m_listen_slots;
    std::vector<Listener> m_listeners;
    std::unordered_map<steam::SteamApiCall, Awaiting> m_awaiting;
    std::vector<std::unique_ptr<Slot>> m_retired;  // fired call results, freed one drain later
    int m_next_handle{1};
};

template <class T> int SteamCallbacks::listen(std::function<void(const T&)> handler)
{
    static_assert(std::is_trivially_copyable_v<T>);
    return listen(T::k_callback_id, sizeof(T), [handler = std::move(handler)](const void* payload) {
        T value;
        std::memcpy(&value, payload, sizeof(T));
        handler(value);
    });
}

template <class T>
bool SteamCallbacks::await_result(steam::SteamApiCall call, std::function<void(const T&, bool)> handler)
{
    static_assert(std::is_trivially_copyable_v<T>);
    return await_result(call, T::k_callback_id, sizeof(T),
                        [handler = std::move(handler)](const void* payload, bool io_failure) {
                            T value;
                            std::memcpy(&value, payload, sizeof(T));
                            handler(value, io_failure);
                        });
}

} // namespace gsscoop::platform
