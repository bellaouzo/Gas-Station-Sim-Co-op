#pragma once
// Reads the meshes of a held tool and builds plain mesh copies of them for ToolCarry. Game thread only.
#include "core/protocol/ItemMessages.h"
#include "core/sync/ToolHold.h"
#include "core/Types.h"

#include <string>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

// The component fields read here; false and one error line if the game's differ.
bool check_tool_mesh_layout(std::string_view system);

// A tool the player can hold: an AKeyItem (broom, bag tool, jerry can, lock pick...).
bool is_tool(RC::Unreal::UObject* actor);

// The tool's visible mesh components that have a mesh set, at most k_max_tool_parts.
std::vector<RC::Unreal::FWeakObjectPtr> tool_meshes(RC::Unreal::UObject* tool);

// What read_part keeps of one component between reads, so a path is built only when its object changes.
struct ToolPartPaths
{
    RC::Unreal::FWeakObjectPtr mesh;
    std::string mesh_path;
    RC::Unreal::FWeakObjectPtr anim;
    std::string anim_path;
};

// The component's mesh, animation and where it is from the tool actor's root at tool. False if it is gone,
// hidden or has no mesh.
bool read_part(RC::Unreal::UObject* component, const core::Pose& tool, ToolPartPaths& paths, core::ToolPart& out);
bool read_part(RC::Unreal::UObject* component, const core::Pose& tool, core::ToolPart& out);
// Where the pawn looks; its rotation if it has no controller.
core::Rot3 view_rotation(RC::Unreal::UObject* pawn);
// What the tool is attached to and how its meshes animate, for the log.
std::string describe_tool(RC::Unreal::UObject* tool, const std::vector<RC::Unreal::FWeakObjectPtr>& meshes);

// A StaticMeshActor or SkeletalMeshActor showing the part's mesh, without collision. Null if the mesh
// can't be loaded.
RC::Unreal::UObject* spawn_part(RC::Unreal::UWorld* world, const core::ToolPart& part);
// Gives a skeletal copy the part's anim Blueprint or animation, or takes it away when the part has none.
// False if there is one and it didn't take.
bool animate_part(RC::Unreal::UObject* actor, const core::ToolPart& part);
// Shows or hides a copy. A hidden skeletal copy stops ticking, so its animation costs nothing.
void show_part(RC::Unreal::UObject* actor, bool skeletal, bool shown);
// The copy's box once placed at its part's offset from a root at the origin.
core::Box part_bounds(RC::Unreal::UObject* actor, const core::ToolPart& part);

// Hangs the copy on the puppet so it moves with it between placements.
void attach_part(RC::Unreal::UObject* actor, RC::Unreal::UObject* puppet);
void set_part_scale(RC::Unreal::UObject* actor, const core::Vec3& scale);
void set_world_pose(RC::Unreal::UObject* actor, const core::Pose& at);

} // namespace gsscoop::game
