#pragma once
// Host: reads what a customer pawn is doing (AAICharacterBase.CurrentActiveTask and TargetActor).
// Game thread only.
#include "core/protocol/CustomerMessages.h"

#include <functional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;
class HookRegistry;

// Host: whether a customer reached its register or pump, where the game adds it to the HUD line. A pump
// task says so itself (TriggeredNotification); a register task is marked when its StartTask runs.
class TaskArrivals
{
  public:
    // active: whether this machine hosts a session now
    void install(HookRegistry& hooks, const char* system, std::function<bool()> active);
    bool arrived(RC::Unreal::UObject* task) const;
    void clear() { m_started.clear(); }

  private:
    std::vector<RC::Unreal::FWeakObjectPtr> m_started;
};

// The task is "None" between tasks. The target is k_no_entity unless it is a shared station.
core::CustomerTaskMsg read_task(RC::Unreal::UObject* pawn, core::NetId id, const EntityRegistry& entities,
                                const TaskArrivals& arrivals);

// The target actor's object name, for the log when it isn't an entity.
std::string target_name(RC::Unreal::UObject* pawn);

} // namespace gsscoop::game
