#pragma once
// Reads, spawns and removes the trash items (ATrashItemBase) and dirt decals (ADirtyDecal) lying in the
// world. Game thread only.
#include "core/sync/LitterSync.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstdint>
#include <functional>
#include <string>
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

    void clear() { m_kept.clear(); }

    // Looks at every live, shown piece of trash and dirt and remembers each for actor() and class_of()
    // until the next scan. Returns the pieces `named` doesn't know, read afresh (all of them without it).
    // A known piece is not read again: only new pieces are compared by where they lie, and reading one
    // takes several calls into the game.
    std::vector<core::LitterSeen> scan(const Named& named = {});
    RC::Unreal::UObject* actor(core::EntityHandle handle) const;
    // The class of a piece the last scan found; null if it found none at this handle.
    const std::string* class_of(core::EntityHandle handle) const;

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, const core::LitterRecord& record);
    void destroy(core::EntityHandle handle);

  private:
    struct Kept
    {
        RC::Unreal::FWeakObjectPtr actor;
        std::string item_class;
        std::uint32_t scan{}; // the last scan that found it
    };

    std::unordered_map<core::EntityHandle, Kept> m_kept;
    std::uint32_t m_scan{};
    ReplicaSpawner m_spawner;
};

core::LitterRecord litter_record(RC::Unreal::UObject* actor);
// litter_record plus the wall a graffiti decal is listed on, which takes a search of every wall.
core::LitterRecord describe_litter(RC::Unreal::UObject* actor);

} // namespace gsscoop::game
