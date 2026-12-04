#pragma once
// Reads, spawns and removes the trash items (ATrashItemBase) and dirt decals (ADirtyDecal) lying in the
// world. Game thread only.
#include "core/sync/LitterSync.h"
#include "game/engine/ReplicaSpawn.h"

#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class LitterActors
{
  public:
    void clear() { m_actors.clear(); }

    // Every live, shown piece of trash and dirt. Remembers each actor for actor() until the next scan.
    std::vector<core::LitterSeen> scan();
    RC::Unreal::UObject* actor(core::EntityHandle handle) const;

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, const core::LitterRecord& record);
    void destroy(core::EntityHandle handle);

  private:
    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_actors;
    ReplicaSpawner m_spawner;
};

core::LitterRecord litter_record(RC::Unreal::UObject* actor);
// litter_record plus the wall a graffiti decal is listed on, which takes a search of every wall.
core::LitterRecord describe_litter(RC::Unreal::UObject* actor);

} // namespace gsscoop::game
