#pragma once
// Hands each shared-state message to the handlers registered for its type, if it came the way that type goes.
#include "Session.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gsscoop::core
{

constexpr bool accepts(Direction dir, Role local)
{
    switch (dir)
    {
    case Direction::Both:
        return true;
    case Direction::ToHost:
        return local == Role::Host;
    case Direction::ToClient:
        return local == Role::Client;
    default:
        return false;
    }
}

template <class Context> class MessageRouter
{
  public:
    // Called from the catch block of a handler that threw, with the name its routes were added under.
    using Fault = std::function<void(MsgType, const std::string& owner)>;

    // Names the handlers added from here on.
    void owner(std::string name)
    {
        m_owners.push_back(std::move(name));
        m_owner = m_owners.size() - 1;
    }
    // With one set, a handler that throws no longer stops the others for that message. Without, it throws on.
    void on_fault(Fault fn) { m_fault = std::move(fn); }

    // Handlers for one type run in the order they were added; first puts this one ahead of the rest.
    template <class M, class Fn> void on(Fn&& fn, bool first = false)
    {
        static_assert(direction_of<M>() != Direction::None, "the session handles this message itself");
        Route route{
            direction_of<M>(), m_owner,
            [fn = std::forward<Fn>(fn)](Context& ctx, PlayerId from, MessageRef msg) { fn(ctx, from, msg.as<M>()); }};
        auto& routes = m_routes[static_cast<std::uint8_t>(M::k_type)];
        routes.insert(first ? routes.begin() : routes.end(), std::move(route));
    }

    // false if nothing here takes this message coming this way
    bool route(Context& ctx, Role local, PlayerId from, MessageRef msg) const
    {
        bool taken = false;
        for (const auto& route : m_routes[static_cast<std::uint8_t>(msg.type())])
        {
            if (accepts(route.dir, local))
            {
                run(route, ctx, from, msg);
                taken = true;
            }
        }
        return taken;
    }

  private:
    struct Route
    {
        Direction dir;
        std::size_t owner;
        std::function<void(Context&, PlayerId, MessageRef)> fn;
    };

    void run(const Route& route, Context& ctx, PlayerId from, MessageRef msg) const
    {
        if (!m_fault)
        {
            route.fn(ctx, from, msg);
            return;
        }
        try
        {
            route.fn(ctx, from, msg);
        }
        catch (...)
        {
            m_fault(msg.type(), m_owners[route.owner]);
        }
    }

    // one slot per MsgType value
    std::array<std::vector<Route>, 256> m_routes;
    std::vector<std::string> m_owners{std::string()};
    std::size_t m_owner{};
    Fault m_fault;
};

} // namespace gsscoop::core
