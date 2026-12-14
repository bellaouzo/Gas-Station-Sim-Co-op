#pragma once
// What the local player's camera looks at, for markers. Game thread only.
#include "core/Types.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

struct LookHit
{
    core::Vec3 pos;
    float distance{};
    RC::Unreal::UObject* actor{}; // null when the hit has no actor, as on landscape
};

// ETraceTypeQuery. The engine's default Pawn and CharacterMesh profiles ignore Visibility; Camera stops at a
// character's capsule.
enum class LookChannel : std::uint8_t
{
    Visibility = 0,
    Camera = 1,
};

// A line from the camera reach units ahead, past the pawn and what it holds. nullopt when nothing is in
// reach or the trace can't run.
std::optional<LookHit> look_trace(RC::Unreal::UObject* controller, RC::Unreal::UObject* pawn, float reach,
                                  LookChannel channel);

// The controller shows the mouse cursor, as in menus and on the shop computer.
bool cursor_shown(RC::Unreal::UObject* controller);

// The object's class name and its parents', without paths.
std::vector<std::string> class_chain(RC::Unreal::UObject* obj);

// The actor this one is attached to (a car door's car), or null.
RC::Unreal::UObject* attach_parent(RC::Unreal::UObject* actor);

} // namespace gsscoop::game
