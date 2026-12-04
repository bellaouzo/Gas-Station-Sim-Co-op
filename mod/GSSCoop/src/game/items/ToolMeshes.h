#pragma once
// Reads the meshes of a held tool and builds plain mesh copies of them for ToolCarry. Game thread only.
#include "core/protocol/Protocol.h"
#include "core/Types.h"

#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

// A tool the player can hold: an AKeyItem (broom, bag tool, jerry can, lock pick...).
bool is_tool(RC::Unreal::UObject* actor);

// The tool's visible mesh components that have a mesh set, at most k_max_tool_parts.
std::vector<RC::Unreal::FWeakObjectPtr> tool_meshes(RC::Unreal::UObject* tool);

// The component's mesh and where it is from the pawn. False if it is gone, hidden or has no mesh.
bool read_part(RC::Unreal::UObject* component, const core::Pose& pawn, core::ToolPart& out);

// A StaticMeshActor or SkeletalMeshActor showing the part's mesh, without collision. Null if the mesh
// can't be loaded.
RC::Unreal::UObject* spawn_part(RC::Unreal::UWorld* world, const core::ToolPart& part);

// Hangs the copy on the puppet at the part's offset, rotation and scale.
void attach_part(RC::Unreal::UObject* actor, RC::Unreal::UObject* puppet, const core::ToolPart& part);
void place_part(RC::Unreal::UObject* actor, const core::ToolPart& part);

} // namespace gsscoop::game
