#include "CustomerReplicas.h"

#include "CustomerAnimState.h"
#include "game/customers/CustomerActors.h"
#include "game/engine/Log.h"

#include <format>

namespace gsscoop::game
{
namespace
{

constexpr double k_sweep_interval = 1.0;

} // namespace

void CustomerReplicas::add(const core::CustomerSpawnMsg& spawn)
{
    if (spawn.vehicle != core::k_no_entity)
    {
        m_cars.add(spawn);
    }
    m_walkers.add(spawn);  // walk-ins too: the client's own walk-in spawning is skipped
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
    m_next_sweep = 0.0;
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

void CustomerReplicas::update(RC::Unreal::UWorld* world, double now)
{
    // Both games load the same save, so this game's customers would sit exactly under the host's
    // replicas. Replicas have no AI controller, so they are never among them.
    if (now >= m_next_sweep)
    {
        m_next_sweep = now + k_sweep_interval;
        if (const int removed = remove_local_customers(); removed > 0)
        {
            m_removed += removed;
            log_info("customers", std::format("removed {} of this game's own customers ({} so far); the host's "
                                              "are shown instead", removed, m_removed));
        }
    }
    m_cars.update(world, now);
    m_walkers.update(world, now, m_cars);
}

} // namespace gsscoop::game
