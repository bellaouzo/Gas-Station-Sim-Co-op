#include "EventShare.h"

#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/players/LocalPlayer.h"
#include "GameEvents.h"

#include <format>
#include <set>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "events";
constexpr double k_check_interval = 1.0;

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
    m_next_check = 0.0;
}

void EventShare::tick(SyncContext& ctx)
{
    if (!m_running || ctx.now < m_next_check)
    {
        return;
    }
    m_next_check = ctx.now + k_check_interval;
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
    std::set<std::string> local;
    std::vector<std::pair<std::string, FWeakObjectPtr>> objects;
    for (UObject* e : active_events(gs))
    {
        if (mirrored_event(short_class(e)) && read_event(e))
        {
            local.insert(class_path(e));
            objects.emplace_back(class_path(e), FWeakObjectPtr(e));
        }
    }
    const auto plan = m_client.plan(local);
    for (const auto& e : plan.start)
    {
        const bool ok = spawn_event(m_classes, find_local_controller(), e);
        log_info(k_system, std::format("started the host's {} until {}{}", short_class_name(e.event_class),
                                       clock_text(e.max), ok ? "" : ": SpawnEvent failed"));
    }
    for (const auto& cls : plan.end)
    {
        for (auto& [path, weak] : objects)
        {
            if (path == cls && end_event(weak.Get()))
            {
                log_info(k_system,
                         std::format("host's {} ended; ending ours at the next game minute", short_class_name(cls)));
            }
        }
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
    for (core::NetId id : ctx.entities.ids())
    {
        UObject* actor = ctx.entities.actor(id);
        if (actor && is_a(actor, L"RuinSpawner"))
        {
            out[id] = actor;
        }
    }
    return out;
}

} // namespace gsscoop::game
