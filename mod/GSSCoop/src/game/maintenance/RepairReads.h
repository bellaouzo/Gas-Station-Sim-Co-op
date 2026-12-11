#pragma once
// Reads of the garage minigame running here and the car meshes it hides, for RepairWatch
// (docs/systems/garage.md, "watching"). Game thread only.
#include "core/sync/RepairFeed.h"
#include "core/Types.h"

#include <cstdint>
#include <optional>
#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game::repair
{

// The live MinigameBaseCamera whose PartToFix is `part`, or null.
RC::Unreal::UObject* minigame_of(RC::Unreal::UObject* part);

struct ReadStats
{
    std::size_t skipped{}; // meshes and scratches too far from the car to send, or past the limit
};

// The minigame's visible meshes against the car's pose, and the car meshes it hides. Ghost meshes (the
// outline of where a piece goes) are left out.
std::optional<core::RepairReading> read_minigame(RC::Unreal::UObject* camera, RC::Unreal::UObject* car,
                                                 core::NetId vehicle, std::uint8_t part, ReadStats& stats);

// The mesh component a HiddenPart names on this machine's copy of the car, or null.
RC::Unreal::UObject* hidden_component(RC::Unreal::UObject* car, const core::HiddenPart& hidden);
// bHiddenInGame of a scene component.
bool hidden_in_game(RC::Unreal::UObject* component);
void set_hidden_in_game(RC::Unreal::UObject* component, bool hidden);

core::Pose car_pose(RC::Unreal::UObject* car);

} // namespace gsscoop::game::repair
