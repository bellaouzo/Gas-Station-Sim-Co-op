// WorkerShare, client side: the host's workers arriving and leaving, and pairing them with this game's own copies.
#include "core/DumpText.h"
#include "core/sync/WorkerPairing.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "WorkerRead.h"
#include "WorkerShare.h"

#include <algorithm>
#include <format>
#include <unordered_map>
#include <Unreal/UObject.hpp>
#include <vector>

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

core::Pose pose_of(const core::WorkerSpawnMsg& spawn)
{
    return core::Pose{spawn.pos, spawn.rot, {}};
}

} // namespace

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
