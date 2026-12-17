#pragma once
// Reads, spawns and removes the stickers the airbrush puts on the station (ADecalToPaint). Game thread only.
#include "core/protocol/DecalMessages.h"
#include "core/sync/LitterSync.h"
#include "game/engine/ReplicaSpawn.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class PlayerDecals
{
  public:
    using Named = std::function<bool(core::EntityHandle)>;

    void clear()
    {
        m_actors.clear();
        m_kept.clear();
        m_on_wreck.clear();
    }
    // The save's sticker layout against the engine's; false turns the feature off.
    bool check_layout(std::string_view system);

    // Every sticker on the station: no airbrush preview, nothing on a junkyard wreck. Remembers each actor for
    // actor() until the next scan. A sticker `named` says is known keeps its place from the scan before.
    std::vector<core::LitterSeen> scan(const Named& named = {});
    RC::Unreal::UObject* actor(core::EntityHandle handle) const;

    // What the game's save keeps of it (GSSGameInstance:CreateSavedDecalData).
    std::optional<core::PlayerDecalLook> read(RC::Unreal::UObject* decal);
    // Made the way a save load makes it (GSSGameInstance:LoadPlayerDecals); null if the game made none.
    RC::Unreal::UObject* spawn(const core::PlayerDecalLook& look);
    void destroy(core::EntityHandle handle);

  private:
    struct Kept
    {
        RC::Unreal::FWeakObjectPtr actor;
        core::LitterSeen seen;
    };

    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_actors;
    std::unordered_map<core::EntityHandle, Kept> m_kept;
    // Stickers found on a junkyard wreck. They are never named, so without this each one would be asked
    // about again on every scan.
    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_on_wreck;
    ReplicaSpawner m_spawner;
    bool m_layout_ok{};
};

// "TextDecal_BP_C \"Open 24h\"" for the log.
std::string sticker_text(const core::PlayerDecalLook& look);

} // namespace gsscoop::game
