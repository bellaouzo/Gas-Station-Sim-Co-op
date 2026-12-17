#include "WorkerShare.h"

#include "core/DumpText.h"
#include "core/protocol/CustomerMessages.h"
#include "core/sync/WorkerPairing.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "WorkerRead.h"

#include <algorithm>
#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "workers";
// The client's save loads its workers a little after the session starts; a worker the host had at
// the join waits this long for its copy before a replica is spawned.
constexpr double k_wait_for_save = 15.0;
constexpr int k_spawns_per_frame = 2;
// Natives the game's Blueprints call when a worker joins or leaves the roster (workers.md, Hook points).
constexpr const char* k_roster_changes[] = {
    "/Script/GSS2.ShiftsManager:EmployeeHired",
    "/Script/GSS2.ShiftsManager:EmployeeFired",
};

core::Pose pose_of(const core::WorkerSpawnMsg& spawn)
{
    return core::Pose{spawn.pos, spawn.rot, {}};
}

} // namespace

void WorkerShare::install(HookRegistry& hooks)
{
    for (const char* path : k_roster_changes)
    {
        hooks.post(path, k_system, [this](HookCall&) {
            if (m_running && m_role == core::Role::Host)
            {
                m_scan.reset();
            }
        });
    }
}

void WorkerShare::routes(SyncRouter& router)
{
    router.on<core::WorkerSpawnMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::WorkerSpawnMsg& m) { on_spawn(m, ctx.now); });
    router.on<core::WorkerGoneMsg>(
        [this](SyncContext&, core::PlayerId, const core::WorkerGoneMsg& m) { on_gone(m.id); });
    router.on<core::AiTransformsMsg>([this](SyncContext& ctx, core::PlayerId, const core::AiTransformsMsg& m) {
        if (m_running && m_show)
        {
            m_replicas.push(m, ctx.now);
        }
    });
    router.on<core::CustomerAnimMsg>([this](SyncContext&, core::PlayerId, const core::CustomerAnimMsg& m) {
        if (m_running && m_show)
        {
            m_replicas.play(m);
        }
    });
    router.on<core::CustomerMontageMsg>([this](SyncContext&, core::PlayerId, const core::CustomerMontageMsg& m) {
        if (m_running && m_show)
        {
            m_replicas.play_montage(m);
        }
    });
}

void WorkerShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
    check_worker_layout(k_system);
}

void WorkerShare::stop()
{
    m_running = false;
    m_show = false;
    m_pair_now = false;
    m_dead_seen = false;
    m_scan.reset();
    m_roster.clear();
    m_actors.clear();
    m_sent.clear();
    m_replicas.clear();
    m_retired.clear();
    m_paired = 0;
    m_spawned = 0;
}

void WorkerShare::dump_state(std::vector<std::string>& out, double) const
{
    if (!m_running)
    {
        return;
    }
    out.push_back(std::format("workers: {} known, showing the host's: {}", m_roster.size(), m_show ? "yes" : "no"));
    for (const auto& [id, spawn] : m_roster.all())
    {
        std::string line = std::format("worker {} {} ({}), roster index {}", id, core::short_path(spawn.pawn_class),
                                       spawn.name, spawn.index);
        if (m_role == core::Role::Client)
        {
            line += m_replicas.adopted_actor(id) ? ", own copy" : m_replicas.actor(id) ? ", replica" : ", not shown";
        }
        out.push_back(std::move(line));
    }
}

core::WorkerSpawnMsg WorkerShare::describe(UObject* pawn) const
{
    core::WorkerSpawnMsg spawn;
    spawn.pawn_class = class_path(pawn);
    spawn.name = narrow(pawn->GetName());
    spawn.index = roster_index(pawn);
    read_pose(pawn, spawn.pos, spawn.rot);
    return spawn;
}

void WorkerShare::tick(SyncContext& ctx)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    if (!m_scan.waiting(ctx.now))
    {
        m_scan.wait(ctx.now);
        drop_dead(ctx);
        scan(ctx);
    }
    if (!m_send.waiting(ctx.now) && ctx.session.has_clients())
    {
        m_send.wait(ctx.now);
        send_poses(ctx, ctx.now);
    }
    if (std::exchange(m_dead_seen, false))
    {
        drop_dead(ctx);
    }
}

std::vector<std::pair<core::NetId, UObject*>> WorkerShare::workers() const
{
    std::vector<std::pair<core::NetId, UObject*>> out;
    if (!m_running)
    {
        return out;
    }
    if (m_role == core::Role::Host)
    {
        for (const auto& [handle, weak] : m_actors)
        {
            if (UObject* pawn = weak.Get())
            {
                out.emplace_back(m_roster.id_of(handle), pawn);
            }
        }
        return out;
    }
    for (const auto& [id, spawn] : m_roster.all())
    {
        out.emplace_back(id, m_replicas.actor(id));
    }
    return out;
}

UObject* WorkerShare::worker(core::NetId id) const
{
    if (!m_running)
    {
        return nullptr;
    }
    if (m_role == core::Role::Client)
    {
        return m_replicas.actor(id);
    }
    for (const auto& [handle, weak] : m_actors)
    {
        if (m_roster.id_of(handle) == id)
        {
            return weak.Get();
        }
    }
    return nullptr;
}

void WorkerShare::scan(SyncContext& ctx)
{
    for (UObject* pawn : worker_pawns())
    {
        if (m_actors.contains(handle_of(pawn)))
        {
            continue; // announced already; describing it again would only be thrown away
        }
        const auto spawn = m_roster.add(handle_of(pawn), describe(pawn), [&ctx] { return ctx.entities.allocate_id(); });
        if (!spawn)
        {
            continue;
        }
        m_actors[handle_of(pawn)] = FWeakObjectPtr(pawn);
        ctx.out.broadcast(*spawn);
        log_info(k_system,
                 std::format("worker {} announced: {} ({}), roster index {}, {} in all", spawn->id,
                             core::short_path(spawn->pawn_class), spawn->name, spawn->index, m_roster.size()));
    }
    m_roster.settle();
}

void WorkerShare::drop_dead(SyncContext& ctx)
{
    std::vector<core::EntityHandle> dead;
    for (const auto& [handle, weak] : m_actors)
    {
        if (!weak.Get())
        {
            dead.push_back(handle);
        }
    }
    for (const auto handle : dead)
    {
        m_actors.erase(handle);
        if (const core::NetId id = m_roster.remove(handle); id != core::k_no_entity)
        {
            m_sent.erase(id);
            ctx.out.broadcast(core::WorkerGoneMsg{id});
            log_info(k_system, std::format("worker {} gone, {} left", id, m_roster.size()));
        }
    }
}

void WorkerShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    for (auto spawn : m_roster.snapshot())
    {
        // where the worker is now and where it sits in the roster now, not at its announcement
        for (const auto& [handle, weak] : m_actors)
        {
            if (UObject* pawn = weak.Get(); pawn && m_roster.id_of(handle) == spawn.id)
            {
                read_pose(pawn, spawn.pos, spawn.rot);
                spawn.index = roster_index(pawn);
            }
        }
        ctx.out.to_player(id, spawn);
    }
    m_sent.clear(); // a worker standing still would otherwise wait for the keepalive
}

void WorkerShare::send_poses(SyncContext& ctx, double now)
{
    core::AiTransformsMsg msg;
    msg.seq = ++m_seq;
    msg.time = now;
    for (const auto& [handle, weak] : m_actors)
    {
        UObject* pawn = weak.Get();
        const core::NetId id = m_roster.id_of(handle);
        if (!pawn)
        {
            m_dead_seen = true;
        }
        if (!pawn || id == core::k_no_entity)
        {
            continue;
        }
        std::uint8_t flags = actor_hidden(pawn) ? core::k_pose_hidden : 0;
        flags |= static_cast<std::uint8_t>((read_movement_type(pawn) << core::k_pose_movement_shift) &
                                           core::k_pose_movement_mask);
        core::AiPose pose{id, {}, {}, flags};
        read_pose(pawn, pose.pos, pose.rot);
        if (!m_sent[id].due(now, pose.pos, pose.rot, flags))
        {
            continue;
        }
        msg.poses.push_back(pose);
    }
    if (msg.poses.empty())
    {
        return;
    }
    for (const auto& part : core::split_transforms(msg))
    {
        ctx.out.broadcast(part, core::Channel::Unreliable);
    }
}

void WorkerShare::on_spawn(const core::WorkerSpawnMsg& spawn, double now)
{
    if (!m_running || !m_roster.on_spawn(spawn))
    {
        return;
    }
    log_info(k_system, std::format("host worker {} ({}, {}), roster index {}, {}, {} known", spawn.id,
                                   core::short_path(spawn.pawn_class), spawn.name, spawn.index,
                                   spawn.fresh ? "hired this session" : "there at the join", m_roster.size()));
    if (m_show)
    {
        m_replicas.add(spawn.id, spawn.pawn_class, pose_of(spawn), spawn.fresh ? 0.0 : now + k_wait_for_save);
        m_pair_now = true;
    }
}

core::NetId WorkerShare::id_of_pawn(UObject* pawn) const
{
    if (!m_running || !pawn)
    {
        return core::k_no_entity;
    }
    return m_role == core::Role::Host ? m_roster.id_of(handle_of(pawn)) : m_replicas.id_of(pawn);
}

UObject* WorkerShare::pawn_of(core::NetId id) const
{
    if (!m_running || id == core::k_no_entity)
    {
        return nullptr;
    }
    if (m_role == core::Role::Client)
    {
        UObject* own = m_replicas.adopted_actor(id);
        return own ? own : m_replicas.actor(id);
    }
    for (const auto& [handle, weak] : m_actors)
    {
        if (m_roster.id_of(handle) == id)
        {
            return weak.Get();
        }
    }
    return nullptr;
}

void WorkerShare::on_gone(core::NetId id)
{
    if (!m_running || !m_roster.on_gone(id))
    {
        return;
    }
    if (m_before_gone)
    {
        if (UObject* pawn = pawn_of(id))
        {
            m_before_gone(pawn);
        }
    }
    if (UObject* copy = m_replicas.adopted_actor(id))
    {
        m_retired.emplace_back(copy);
    }
    m_replicas.remove(id);
    log_info(k_system, std::format("host worker {} gone, {} left", id, m_roster.size()));
}

void WorkerShare::update(UWorld* world, UObject*, double now)
{
    if (!m_running || !m_show)
    {
        return;
    }
    if (m_pair_now || !m_pair.waiting(now))
    {
        m_pair_now = false;
        m_pair.wait(now);
        pair_with_copies();
    }
    int spawn_budget = k_spawns_per_frame;
    const int before = spawn_budget;
    m_replicas.update(world, now, m_no_cars, spawn_budget);
    m_spawned += before - spawn_budget;
}

// The save a client joined with already holds the host's workers, frozen where they stood. They are
// moved to the host's poses instead of spawning a second set.
void WorkerShare::pair_with_copies()
{
    const auto missing = m_replicas.unattached();
    if (missing.empty())
    {
        return;
    }
    std::vector<core::WorkerWant> wants;
    for (const auto& [id, cls] : missing)
    {
        if (const auto* spawn = m_roster.find(id))
        {
            wants.push_back({id, cls, spawn->name, spawn->index, spawn->pos});
        }
    }
    std::vector<core::WorkerHave> haves;
    std::unordered_map<core::EntityHandle, UObject*> pawns;
    for (UObject* pawn : worker_pawns())
    {
        const bool retired = std::any_of(m_retired.begin(), m_retired.end(),
                                         [pawn](const FWeakObjectPtr& weak) { return weak.Get() == pawn; });
        if (retired || m_replicas.id_of(pawn) != core::k_no_entity)
        {
            continue;
        }
        const core::EntityHandle handle = handle_of(pawn);
        pawns[handle] = pawn;
        haves.push_back({handle, class_path(pawn), narrow(pawn->GetName()), roster_index(pawn), actor_location(pawn)});
    }
    for (const auto& pair : core::pair_workers(wants, haves))
    {
        if (m_replicas.adopt(pair.id, pawns[pair.handle]))
        {
            ++m_paired;
            log_info(k_system, std::format("host worker {} paired with this game's own {}", pair.id,
                                           narrow(pawns[pair.handle]->GetName())));
        }
    }
}

} // namespace gsscoop::game
