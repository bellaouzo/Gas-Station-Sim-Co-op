#pragma once
// Runs a register's conveyor belt on this machine while another player holds Shift at it: the belt's
// scroll and its start and stop sounds, nothing that moves products or starts the minigame. Game thread.
#include "core/Types.h"
#include "game/engine/CachedObject.h"

#include <set>

namespace gsscoop::game
{

class EntityRegistry;

class BeltMotion
{
  public:
    // wanted: the registers whose belt runs for a player watched here. A belt runs on this machine only
    // while its own player isn't in a checkout, as the scroll is one value for every register.
    void sync(const std::set<core::NetId>& wanted, const EntityRegistry& entities, double now);
    void stop_all(const EntityRegistry& entities);
    std::size_t running() const { return m_running.size(); }

  private:
    void run(RC::Unreal::UObject* station, bool on, double now);

    std::set<core::NetId> m_running;
    SingletonCache m_singletons;
};

} // namespace gsscoop::game
