#pragma once
// The scratch decals of the door minigame (AScratchActor), read for RepairWatch and shown as plain decal
// copies on the other machines (docs/systems/garage.md, "watching"). Game thread only.
#include "core/protocol/WatchMessages.h"
#include "core/Types.h"

#include <cstdint>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game::repair
{

// Gives each scratch the same slot for as long as it lives.
class DecalSlots
{
  public:
    static constexpr std::uint8_t k_none = 255;

    std::uint8_t slot(RC::Unreal::UObject* scratch);
    void clear() { m_slots.clear(); }

  private:
    std::vector<RC::Unreal::FWeakObjectPtr> m_slots;
};

// Every live scratch here against the car's pose. `skipped` counts those that couldn't be sent.
std::vector<core::RepairDecal> read_scratches(const core::Pose& car, DecalSlots& slots, std::size_t& skipped);

// A DecalActor showing the scratch, placed by the caller. Null if the material can't be loaded.
RC::Unreal::UObject* spawn_scratch(RC::Unreal::UWorld* world, const core::RepairDecal& decal);
// The copy's material Opacity, as the game sets it on a scratch.
void set_scratch_opacity(RC::Unreal::UObject* copy, float opacity);

} // namespace gsscoop::game::repair
