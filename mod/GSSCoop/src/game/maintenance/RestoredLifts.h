#pragma once
// Host: a car lift a loaded save left raised with a job on it (docs/systems/garage.md, "After a load"). The
// lift's Instaginator is not saved, and the lift only ends a job after the last fix when it holds a player,
// so the repaired car stayed on the lift until someone pressed the button. The host's player is put there
// and the job's last-fix check runs again. Game thread only.
#include "core/sync/LiftRestore.h"

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;

class RestoredLifts
{
  public:
    void update(const EntityRegistry& entities, RC::Unreal::UObject* pawn, double now);
    void clear() { m_restore.clear(); }

  private:
    core::LiftRestore m_restore;
};

} // namespace gsscoop::game
