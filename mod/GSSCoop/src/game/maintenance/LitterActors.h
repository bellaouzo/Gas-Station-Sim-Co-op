#pragma once
// Reads, spawns and removes the trash items (ATrashItemBase) and dirt decals (ADirtyDecal) lying in the
// world. Game thread only.
#include "core/sync/LitterSync.h"
#include "game/engine/ReplicaSpawn.h"

#include <functional>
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
    using Named = std::function<bool(core::EntityHandle)>;

    void clear()
    {
        m_actors.clear();
        m_kept.clear();
    }

    // Every live, shown piece of trash and dirt. Remembers each actor for actor() until the next scan.
    // A piece `named` says is known keeps the record from its last scan, since only new pieces are
    // compared by where they lie and reading one takes several calls into the game.
    std::vector<core::LitterSeen> scan(const Named& named = {});
    RC::Unreal::UObject* actor(core::EntityHandle handle) const;

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, const core::LitterRecord& record);
    void destroy(core::EntityHandle handle);

  private:
    struct Kept
    {
        RC::Unreal::FWeakObjectPtr actor;
        core::LitterSeen seen;
    };

    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_actors;
    std::unordered_map<core::EntityHandle, Kept> m_kept;
    ReplicaSpawner m_spawner;
};

core::LitterRecord litter_record(RC::Unreal::UObject* actor);
// litter_record plus the wall a graffiti decal is listed on, which takes a search of every wall.
core::LitterRecord describe_litter(RC::Unreal::UObject* actor);

} // namespace gsscoop::game
