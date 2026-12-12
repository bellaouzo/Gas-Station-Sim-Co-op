#pragma once
// Graffiti decals (DenisDecal_C, BikerDecals_C): their look and the wall that lists them
// (docs/systems/events.md). Game thread only.
#include "core/protocol/LitterMessages.h"

#include <optional>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// None for anything that isn't graffiti. The wall is left to find_wall.
std::optional<core::LitterDecal> read_graffiti(RC::Unreal::UObject* actor);
// Fills in the wall whose InteractableDecals lists the decal, if one does.
void find_wall(RC::Unreal::UObject* actor, core::LitterDecal& decal);
// Before BeginPlay, so the copy takes the host's material instead of rolling its own.
void set_graffiti(RC::Unreal::UObject* actor, const core::LitterDecal& decal);
// Lists the copy on the wall at decal.wall_pos, so painting that wall removes it. False if no wall is there.
bool add_to_wall(RC::Unreal::UObject* actor, const core::LitterDecal& decal);
// Takes these decals (compared by address only, so they may be gone) and empty entries out of every
// wall's InteractableDecals. Returns how many entries it took out.
int remove_from_walls(const std::vector<RC::Unreal::UObject*>& decals);

} // namespace gsscoop::game
