#pragma once
// This machine's actor for each shared item, and the motion of items another player moves.
// Game thread only.
#include "core/protocol/ItemMessages.h"
#include "core/sync/EntityTable.h"
#include "core/sync/Interpolator.h"
#include "core/sync/ItemMotion.h"
#include "core/sync/ItemTable.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstdint>
#include <map>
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

class ItemReplicas
{
  public:
    // restore: items still moved by someone else are given back to physics, so none is left in mid-air
    void clear(bool restore);

    void bind(core::NetId id, RC::Unreal::UObject* actor);
    RC::Unreal::UObject* actor(core::NetId id) const;
    core::NetId id_of(RC::Unreal::UObject* actor) const;
    bool bound(RC::Unreal::UObject* actor) const { return id_of(actor) != core::k_no_entity; }
    // The copy follows another player's stream.
    bool following(RC::Unreal::UObject* actor) const;
    // The actor, spawned from the record if this machine has none. Null if the class can't be spawned.
    RC::Unreal::UObject* spawn_copy(RC::Unreal::UWorld* world, core::NetId id, const core::ItemRecord& record);
    // Destroys this machine's actor and forgets the id.
    void destroy(core::NetId id);
    void forget(core::NetId id);
    // Ids whose actor is gone.
    std::vector<core::NetId> dead() const;

    // The local player took the item, so the game moves it now. The next show sets it up again.
    void taken_over(core::NetId id);
    // Applies the record to an item this machine doesn't own: follows its owner, or lies at its pose.
    void show(core::NetId id, const core::ItemRecord& record);
    void push(core::NetId id, const core::ItemPose& pose, std::uint32_t seq, double time, double now);
    // Moves every item another player owns to its interpolated pose. One whose owner has gone quiet falls.
    void update(double now);

  private:
    struct Entry
    {
        RC::Unreal::FWeakObjectPtr actor;
        core::Interpolator motion;
        core::PlayerId follows{core::k_no_player}; // owner it was last set up for; none while it lies still
        bool set_up{};
        core::StreamWatch poses;
    };

    void set_up_follow(Entry& e, RC::Unreal::UObject* obj, const core::Pose& pose);

    std::map<core::NetId, Entry> m_items;
    std::unordered_map<core::EntityHandle, core::NetId> m_by_handle;
    ReplicaSpawner m_spawner;
    double m_now{};
};

} // namespace gsscoop::game
