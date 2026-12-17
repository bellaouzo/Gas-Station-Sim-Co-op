#pragma once
// Reads, spawns, moves and removes the shelves (AShelf), movable decorations (ADecorationBase) and trash bins
// (ATrashBin) players place in construction mode. Game thread only.
#include "core/sync/PlacementSync.h"
#include "game/engine/ReplicaSpawn.h"

#include <optional>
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
    void clear()
    {
        m_actors.clear();
        m_known.clear();
        m_prefix.clear();
        m_held = nullptr;
        m_edited = nullptr;
        m_held_piece = false;
    }

    // Every live piece. Remembers each actor for actor() until the next scan. pawn is the local player:
    // what it holds or edits with the hammer is not settled, nor a piece that moved since the last scan.
    std::vector<core::PieceSeen> scan(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn);
    RC::Unreal::UObject* actor(core::EntityHandle handle) const;
    // Called every frame: true when the local player put down the piece it held, or its hammer let go of
    // the one it was moving.
    bool let_go(RC::Unreal::UObject* pawn);
    // The same tests scan() makes, for one actor.
    core::PieceSeen describe(RC::Unreal::UObject* actor, RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn) const;

    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, const core::PieceRecord& record);
    // Teleports the piece and reads back where it stands; none if the actor is gone.
    std::optional<core::PieceRecord> place(core::EntityHandle handle, const core::Vec3& pos, const core::Rot3& rot);
    void destroy(core::EntityHandle handle);

    // For the log: counts by class, and the flags of the first few pieces.
    std::vector<std::string> report(const std::vector<core::PieceSeen>& seen, RC::Unreal::UObject* pawn) const;
    // For the log: the placeable the local player holds or edits with the hammer, if any.
    std::optional<std::string> hand(RC::Unreal::UObject* pawn) const;

    // A class this system may spawn: content (not native) and a child of Shelf, DecorationBase or TrashBin.
    bool placeable_class(const std::string& path);
    // Stays in place for adding, so the actor can be named before the next scan.
    void remember(RC::Unreal::UObject* actor);

  private:
    // What a scan keeps about one actor: the parts that never change while it lives, read once, and where
    // it stood on the last scan.
    struct Known
    {
        RC::Unreal::FWeakObjectPtr actor;
        std::string piece_class;
        bool from_level{};
        bool persistent{};
        bool posed{};
        core::Vec3 pos;
        core::Rot3 rot;
    };

    static Known read_fixed(RC::Unreal::UObject* actor, const std::string& prefix);
    core::PieceSeen seen_of(RC::Unreal::UObject* actor, RC::Unreal::UObject* held, RC::Unreal::UObject* edited,
                            const Known& known) const;

    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_actors;
    std::unordered_map<core::EntityHandle, Known> m_known;
    std::string m_prefix; // of the world m_known was read in
    // What the local player held and edited on the last let_go(); compared only, never dereferenced.
    RC::Unreal::UObject* m_held{};
    RC::Unreal::UObject* m_edited{};
    bool m_held_piece{};
    ReplicaSpawner m_spawner;
};

bool is_piece(RC::Unreal::UObject* obj);
bool is_decoration(RC::Unreal::UObject* obj);
float distance_cm(const core::Vec3& a, const core::Vec3& b);

} // namespace gsscoop::game
