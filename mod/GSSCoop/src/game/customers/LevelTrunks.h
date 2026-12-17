#pragma once
// Trunks placed in a level instead of on a customer car, such as the tutorial's MuscleCar_MaskBack3_8
// (MuscleCar_MaskBackFake_C, quest 24). The host registers them as entities, so TrunkShare sends and grants
// them like a car's trunk; their open is the game's own on the host, which fires its OnMaskOpened.
// Game thread only.
#include "core/Every.h"
#include "core/sync/TrunkSync.h"
#include "core/Types.h"
#include "game/players/LocalPlayer.h"

#include <optional>
#include <set>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;
class ReplicaSpawner;

class LevelTrunks
{
  public:
    // host: registers the level trunks it doesn't know yet, every few seconds (sublevels stream in)
    void scan(EntityRegistry& entities, const std::set<RC::Unreal::UObject*>& car_trunks, double now);
    // Whether scan() will look now, which is when it needs every car's trunk.
    bool scan_due(double now) const { return !m_scan.waiting(now); }
    bool contains(core::NetId id) const { return m_ids.contains(id); }
    const std::set<core::NetId>& ids() const { return m_ids; }
    void clear();

    // Both sides: the trunk an entity id names, or null.
    static RC::Unreal::UObject* trunk(const EntityRegistry& entities, core::NetId id);

    // host: opens it for another player with the game's OpenMask, so this machine's quests and stats see it,
    // then takes back what the open gave this player, and the trunk's cards, for the picker.
    std::optional<core::LevelLoot> open_for_other(RC::Unreal::UObject* trunk, double now);
    // client: the host opened it for this player
    void receive(const core::LevelLoot& loot, ReplicaSpawner& classes, double now);

  private:
    RC::Unreal::UObject* inventory(const wchar_t* name, double now);

    std::set<core::NetId> m_ids;
    core::Every m_scan{5.0};
    LocalPlayer m_local;
};

} // namespace gsscoop::game
