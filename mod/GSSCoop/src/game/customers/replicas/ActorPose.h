#pragma once
// An actor's world pose read from its root component's fields. The replicas ask for it every frame, and the
// game's own getters are a call each. Game thread only.
#include "core/Types.h"

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// Falls back to the game's getters when the root is attached to something (its fields are then relative
// to that) or the fields can't be read.
void quick_pose(RC::Unreal::UObject* actor, core::Vec3& pos, core::Rot3& rot);
core::Vec3 quick_location(RC::Unreal::UObject* actor);

} // namespace gsscoop::game
