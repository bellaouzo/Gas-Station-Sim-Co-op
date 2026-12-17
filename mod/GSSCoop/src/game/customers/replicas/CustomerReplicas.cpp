#include "CustomerReplicas.h"

#include "ActorPose.h"
#include "CustomerAnimState.h"
#include "game/customers/CustomerActors.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"

#include <format>

namespace gsscoop::game
{
namespace
{

constexpr double k_fast_sweep_time = 10.0; // after the replicas start
// Spawning runs the actor's construction and BeginPlay, tens of milliseconds for a car or a customer,
// so a new customer's car and body come in on separate frames, and so does everyone on join.
constexpr int k_spawns_per_frame = 1;

} // namespace

void CustomerReplicas::add(const core::CustomerSpawnMsg& spawn)
{
    if (spawn.vehicle != core::k_no_entity)
    {
        m_cars.add(spawn);
    }
    m_walkers.add(spawn); // walk-ins too: the client's own walk-in spawning is skipped
}

void CustomerReplicas::remove(core::NetId id)
{
    m_cars.remove(id);
    m_walkers.remove(id);
}

void CustomerReplicas::clear()
{
    m_cars.clear();
    m_walkers.clear();
    m_started = -1.0;
    m_last_update = -1.0;
    m_fast_sweep.reset();
    m_slow_sweep.reset();
    m_removed = 0;
}

void CustomerReplicas::push(const core::AiTransformsMsg& msg, double now)
{
    m_cars.push(msg, now);
    m_walkers.push(msg, now);
}

void CustomerReplicas::play(const core::CustomerAnimMsg& anim)
{
    m_walkers.play(anim);
}

void CustomerReplicas::play_montage(const core::CustomerMontageMsg& montage)
{
    if (RC::Unreal::UObject* car = m_cars.actor(montage.id))
    {
        game::play_montage(car, montage);
        return;
    }
    m_walkers.play_montage(montage);
}

void CustomerReplicas::update(RC::Unreal::UWorld* world, RC::Unreal::UObject* viewer, double now)
{
    // Both games load the same save, so this game's customers would sit exactly under the host's
    // replicas. Replicas have no AI controller, so they are never among them.
    if (m_started < 0.0)
    {
        m_started = now;
    }
    if ((now - m_started < k_fast_sweep_time ? m_fast_sweep : m_slow_sweep).due(now))
    {
        if (const int removed = remove_local_customers(); removed > 0)
        {
            m_removed += removed;
            log_info("customers", std::format("removed {} of this game's own customers ({} so far); the host's "
                                              "are shown instead",
                                              removed, m_removed));
        }
    }
    core::PlaceView view;
    view.frame_seconds = m_last_update < 0.0 ? 0.0 : now - m_last_update;
    m_last_update = now;
    if (live_actor(viewer))
    {
        view.at = quick_location(viewer);
        view.known = true;
    }
    int spawn_budget = k_spawns_per_frame;
    m_cars.update(world, now, spawn_budget, view);
    m_walkers.update(world, now, m_cars, spawn_budget, view);
}

} // namespace gsscoop::game
