#include "CustomerReplicas.h"

#include "CustomerAnimState.h"
#include "game/customers/CustomerActors.h"
#include "game/engine/Log.h"

#include <format>

namespace gsscoop::game
{

void CustomerReplicas::add(const core::CustomerSpawnMsg& spawn)
{
    if (spawn.vehicle != core::k_no_entity)
    {
        m_cars.add(spawn);
        m_walkers.add(spawn);
    }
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
    m_cleared = false;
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
    if (!m_cleared)
    {
        // Both games load the same save, so this game's customers would sit exactly under the
        // host's replicas. New ones are already skipped by ClientAuthority.
        m_cleared = true;
        const int removed = remove_local_customers();
        log_info("customers",
                 std::format("removed {} of this game's own customers; the host's are shown instead", removed));
    }
    m_cars.update(world, now);
    m_walkers.update(world, now, m_cars);
}

} // namespace gsscoop::game
