#include "EventShare.h"

#include "core/protocol/EventMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/players/LocalPlayer.h"
#include "GameEvents.h"

#include <format>
#include <set>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "events";

std::wstring short_class(UObject* obj)
{
    auto* cls = obj ? obj->GetClassPrivate() : nullptr;
    return cls ? cls->GetName() : std::wstring{};
}

std::string clock_text(const core::EventClock& c)
{
    return std::format("day {} {:02}:{:02}", c.days, c.hours, c.minutes);
}

std::string list_text(const core::GameEventsMsg& msg)
{
    std::string out;
    for (const auto& e : msg.running)
    {
        out +=
            std::format("{}{} until {}", out.empty() ? "" : ", ", short_class_name(e.event_class), clock_text(e.max));
    }
    return out.empty() ? "none" : out;
}

} // namespace

void EventShare::routes(SyncRouter& router)
{
    router.on<core::GameEventsMsg>([this](SyncContext&, core::PlayerId, const core::GameEventsMsg& m) {
        if (m_running)
        {
            log_info(k_system, "host events running: " + list_text(m));
            m_client.on_events(m);
        }
    });
    router.on<core::RuinStateMsg>([this](SyncContext&, core::PlayerId, const core::RuinStateMsg& m) {
        if (m_running)
        {
            log_info(k_system, std::format("host ruins: {} spawners hold one", m.with_ruin.size()));
            m_ruin_client.on_state(m);
        }
    });
}

void EventShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    check_event_layout(k_system); // ruins don't need it
    if (ctx.role == core::Role::Host)
    {
        ctx.entities.track_all_of(L"RuinSpawner");
    }
}

void EventShare::stop()
{
    m_running = false;
    m_host.clear();
    m_client.clear();
    m_ruin_host.clear();
    m_ruin_client.clear();
    m_singletons.clear();
    m_check.reset();
}

void EventShare::tick(SyncContext& ctx)
{
    if (!m_running || m_check.waiting(ctx.now))
    {
        return;
    }
    m_check.wait(ctx.now);
    if (m_role == core::Role::Host)
    {
        host_tick(ctx);
        return;
    }
    client_events(ctx);
    client_ruins(ctx);
}

void EventShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_running)
    {
        ctx.out.to_player(id, m_host.snapshot());
        ctx.out.to_player(id, m_ruin_host.snapshot());
    }
}

std::string EventShare::dump() const
{
    return m_running ? std::format("events: {} mirrored running on the host", m_host.snapshot().running.size())
                     : std::string{};
}

void EventShare::host_tick(SyncContext& ctx)
{
    UObject* gs = m_singletons.find(L"GSSGameState", ctx.now);
    if (gs)
    {
        std::vector<core::RunningEvent> running;
        for (UObject* e : active_events(gs))
        {
            if (mirrored_event(short_class(e)))
            {
                if (auto r = read_event(e))
                {
                    running.push_back(std::move(*r));
                }
            }
        }
        if (auto msg = m_host.update(running))
        {
            log_info(k_system, "events running: " + list_text(*msg));
            ctx.out.broadcast(*msg);
        }
    }
    std::vector<core::NetId> with_ruin;
    for (const auto& [id, spawner] : ruin_spawners(ctx))
    {
        if (spawned_ruin(spawner))
        {
            with_ruin.push_back(id);
        }
    }
    if (auto msg = m_ruin_host.update(std::move(with_ruin)))
    {
        log_info(k_system, std::format("ruins changed: {} spawners hold one", msg->with_ruin.size()));
        ctx.out.broadcast(*msg);
    }
}

void EventShare::client_events(SyncContext& ctx)
{
    UObject* gs = m_singletons.find(L"GSSGameState", ctx.now);
    if (!gs)
    {
        return;
    }
    // An event that is ending (Finish set) no longer counts as running but is still here until it finishes.
    std::set<std::string> running;
    std::set<std::string> present = events_showing();
    std::vector<std::pair<std::string, FWeakObjectPtr>> objects;
    for (UObject* e : active_events(gs))
    {
        if (mirrored_event(short_class(e)))
        {
            const std::string path = class_path(e);
            present.insert(path);
            objects.emplace_back(path, FWeakObjectPtr(e));
            if (read_event(e))
            {
                running.insert(path);
            }
        }
    }
    const auto plan = m_client.plan(running, present, ctx.now);
    for (const auto& e : plan.start)
    {
        const bool ok = spawn_event(m_classes, find_local_controller(), e);
        log_info(k_system, std::format("started the host's {} until {}{}", short_class_name(e.event_class),
                                       clock_text(e.max), ok ? "" : ": SpawnEvent failed"));
    }
    for (const auto& cls : plan.end)
    {
        int ended = 0;
        for (auto& [path, weak] : objects)
        {
            if (path == cls && end_event(weak.Get()))
            {
                ++ended;
            }
        }
        const int removed = stop_event_visuals(cls);
        if (ended > 0 || removed > 0)
        {
            log_info(k_system, std::format("host's {} ended; ended ours ({} event(s) set to finish, {} storm actor(s) "
                                           "removed)",
                                           short_class_name(cls), ended, removed));
        }
    }
    for (const auto& cls : plan.force)
    {
        int finished = 0;
        for (auto& [path, weak] : objects)
        {
            if (path == cls && finish_event(weak.Get()))
            {
                ++finished;
            }
        }
        const int removed = stop_event_visuals(cls);
        log_info(k_system, std::format("host's {} is over but ours was still here; finished {} event(s), removed {} "
                                       "storm actor(s)",
                                       short_class_name(cls), finished, removed));
    }
}

void EventShare::client_ruins(SyncContext& ctx)
{
    const auto spawners = ruin_spawners(ctx);
    std::map<core::NetId, bool> local;
    for (const auto& [id, spawner] : spawners)
    {
        local[id] = spawned_ruin(spawner) != nullptr;
    }
    const auto plan = m_ruin_client.plan(local);
    for (core::NetId id : plan.spawn)
    {
        UObject* spawner = spawners.at(id);
        try_spawn_ruin(spawner);
        const bool spawned = spawned_ruin(spawner) != nullptr;
        log_info(k_system, std::format("ruin spawner {}: {}", id,
                                       spawned ? "spawned the host's ruin" : "TrySpawnRuin made none"));
    }
    for (core::NetId id : plan.remove)
    {
        FWeakObjectPtr ruin(spawned_ruin(spawners.at(id)));
        destroy_actor(ruin);
        log_info(k_system, std::format("ruin spawner {}: removed a ruin the host no longer has", id));
    }
}

std::map<core::NetId, UObject*> EventShare::ruin_spawners(SyncContext& ctx) const
{
    std::map<core::NetId, UObject*> out;
    for (const core::NetId id : ctx.entities.ids_of_class(L"RuinSpawner"))
    {
        if (UObject* actor = ctx.entities.actor(id))
        {
            out[id] = actor;
        }
    }
    return out;
}

} // namespace gsscoop::game
