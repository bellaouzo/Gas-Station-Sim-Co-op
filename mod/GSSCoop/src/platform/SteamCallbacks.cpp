#include "platform/SteamCallbacks.h"

#include "platform/SteamApi.h"

#include <algorithm>
#include <utility>

namespace gsscoop::platform
{
namespace
{

using steam::SteamApiCall;

// Same layout as the SDK's CCallbackBase, which steam_api64.dll calls through. MSVC orders overloaded
// virtuals in its own way, so both run overloads keep one name and the SDK's declaration order.
class CallbackBase
{
  public:
    virtual void run(void* payload) = 0;
    virtual void run(void* payload, bool io_failure, SteamApiCall call) = 0;
    virtual int callback_size_bytes() = 0;

  protected:
    std::uint8_t m_flags{};  // owned by Steam: 1 while registered, 2 for game server callbacks
    int m_callback_id{};
};
static_assert(sizeof(CallbackBase) == 16);

std::mutex g_hook_mutex;
SteamCallbacks* g_hook_sink = nullptr;

void on_connection_status(steam::ConnectionStatusChanged* status)
{
    std::lock_guard lock(g_hook_mutex);
    if (g_hook_sink != nullptr && status != nullptr)
    {
        g_hook_sink->enqueue(steam::ConnectionStatusChanged::k_callback_id, steam::k_invalid_api_call, false, status,
                             sizeof(*status));
    }
}

} // namespace

class SteamCallbacks::Slot final : public CallbackBase
{
  public:
    Slot(SteamCallbacks& owner, int callback_id, std::size_t size, SteamApiCall call)
        : m_owner(owner), m_size(size), m_call(call)
    {
        m_callback_id = callback_id;
    }

    void run(void* payload) override { m_owner.enqueue(m_callback_id, m_call, false, payload, m_size); }

    void run(void* payload, bool io_failure, SteamApiCall) override
    {
        m_owner.enqueue(m_callback_id, m_call, io_failure, payload, m_size);
    }

    int callback_size_bytes() override { return static_cast<int>(m_size); }

    bool registered() const { return m_registered; }
    void set_registered(bool registered) { m_registered = registered; }

  private:
    bool m_registered{};
    SteamCallbacks& m_owner;
    std::size_t m_size;
    SteamApiCall m_call;  // 0 for plain callbacks
};

SteamCallbacks::SteamCallbacks()
{
    std::lock_guard lock(g_hook_mutex);
    if (g_hook_sink == nullptr)
    {
        g_hook_sink = this;
    }
}

SteamCallbacks::~SteamCallbacks()
{
    shutdown();
}

StatusFn SteamCallbacks::status_hook()
{
    return &on_connection_status;
}

int SteamCallbacks::listen(int callback_id, std::size_t payload_size, Handler handler)
{
    auto& slot = m_listen_slots[callback_id];
    if (!slot)
    {
        slot = std::make_unique<Slot>(*this, callback_id, payload_size, steam::k_invalid_api_call);
    }
    const int handle = m_next_handle++;
    m_listeners.push_back(Listener{handle, callback_id, std::move(handler)});
    register_pending();
    return handle;
}

void SteamCallbacks::unlisten(int handle)
{
    std::erase_if(m_listeners, [&](const Listener& l) { return l.handle == handle; });
}

bool SteamCallbacks::await_result(SteamApiCall call, int callback_id, std::size_t payload_size, ResultHandler handler)
{
    if (call == steam::k_invalid_api_call)
    {
        return false;
    }
    cancel(call);
    auto slot = std::make_unique<Slot>(*this, callback_id, payload_size, call);
    if (!steam::register_call_result(slot.get(), call))
    {
        return false;
    }
    m_awaiting[call] = Awaiting{std::move(slot), std::move(handler)};
    return true;
}

void SteamCallbacks::cancel(SteamApiCall call)
{
    const auto it = m_awaiting.find(call);
    if (it == m_awaiting.end())
    {
        return;
    }
    steam::unregister_call_result(it->second.slot.get(), call);
    m_retired.push_back(std::move(it->second.slot));
    m_awaiting.erase(it);
}

void SteamCallbacks::register_pending()
{
    if (!steam::available())
    {
        return;
    }
    for (auto& [id, slot] : m_listen_slots)
    {
        if (!slot->registered())
        {
            slot->set_registered(steam::register_callback(slot.get(), id));
        }
    }
}

void SteamCallbacks::enqueue(int callback_id, SteamApiCall call, bool io_failure, const void* payload,
                             std::size_t size)
{
    Pending pending{callback_id, call, io_failure, {}};
    if (payload != nullptr)
    {
        const auto* bytes = static_cast<const std::uint8_t*>(payload);
        pending.payload.assign(bytes, bytes + size);
    }
    std::lock_guard lock(m_mutex);
    if (!m_closed)
    {
        m_queue.push_back(std::move(pending));
    }
}

void SteamCallbacks::drain()
{
    register_pending();
    std::vector<Pending> batch;
    {
        std::lock_guard lock(m_mutex);
        batch.swap(m_queue);
    }
    m_retired.clear();
    for (const auto& pending : batch)
    {
        if (pending.call != steam::k_invalid_api_call)
        {
            deliver_result(pending);
        }
        else
        {
            deliver(pending);
        }
    }
}

void SteamCallbacks::deliver(const Pending& pending)
{
    // copied, so a handler may listen or unlisten while we loop
    std::vector<Handler> handlers;
    for (const auto& l : m_listeners)
    {
        if (l.callback_id == pending.callback_id)
        {
            handlers.push_back(l.handler);
        }
    }
    for (const auto& handler : handlers)
    {
        handler(pending.payload.data());
    }
}

void SteamCallbacks::deliver_result(const Pending& pending)
{
    const auto it = m_awaiting.find(pending.call);
    if (it == m_awaiting.end())
    {
        return;
    }
    ResultHandler handler = std::move(it->second.handler);
    m_retired.push_back(std::move(it->second.slot));
    m_awaiting.erase(it);
    handler(pending.payload.data(), pending.io_failure);
}

void SteamCallbacks::shutdown()
{
    {
        std::lock_guard lock(g_hook_mutex);
        if (g_hook_sink == this)
        {
            g_hook_sink = nullptr;
        }
    }
    for (auto& [id, slot] : m_listen_slots)
    {
        if (slot->registered())
        {
            steam::unregister_callback(slot.get());
        }
    }
    for (auto& [call, awaiting] : m_awaiting)
    {
        steam::unregister_call_result(awaiting.slot.get(), call);
    }
    {
        std::lock_guard lock(m_mutex);
        m_closed = true;
        m_queue.clear();
    }
    m_listeners.clear();
    m_awaiting.clear();
    m_retired.clear();
    m_listen_slots.clear();
}

} // namespace gsscoop::platform
