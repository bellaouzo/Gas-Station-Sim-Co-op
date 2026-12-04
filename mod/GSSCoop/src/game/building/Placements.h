#pragma once
// Reads, spawns, moves and removes the shelves (AShelf) and movable decorations (ADecorationBase) players
// place in construction mode. Game thread only.
#include "core/sync/PlacementSync.h"
#include "game/engine/ReplicaSpawn.h"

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

class Placements
{
  public:
    void clear() { m_actors.clear(); }

    // Every live piece. Remembers each actor for actor() until the next scan. pawn is the local player:
    // what it holds or edits with the hammer is not settled.
    std::vector<core::PieceSeen> scan(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn);
    RC::Unreal::UObject* actor(core::EntityHandle handle) const;
    // The same tests scan() makes, for one actor.
    core::PieceSeen describe(RC::Unreal::UObject* actor, RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn) const;

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, const core::PieceRecord& record);
    void place(core::EntityHandle handle, const core::Vec3& pos, const core::Rot3& rot);
    void destroy(core::EntityHandle handle);

    // A class this system may spawn: content (not native) and a child of Shelf or DecorationBase.
    bool placeable_class(const std::string& path);
    // Stays in place for adding, so the actor can be named before the next scan.
    void remember(RC::Unreal::UObject* actor);

  private:
    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_actors;
    ReplicaSpawner m_spawner;
};

bool is_piece(RC::Unreal::UObject* obj);
bool is_decoration(RC::Unreal::UObject* obj);
float distance_cm(const core::Vec3& a, const core::Vec3& b);

} // namespace gsscoop::game
