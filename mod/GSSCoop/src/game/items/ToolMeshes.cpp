#include "ToolMeshes.h"

#include "core/sync/ToolSync.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstdint>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::uint8_t k_snap = 2;       // EAttachmentRule::SnapToTarget
constexpr std::uint8_t k_keep_world = 1; // EAttachmentRule::KeepWorld
constexpr std::uint8_t k_movable = 2;    // EComponentMobility::Movable

UClass* find_class(const wchar_t* path)
{
    return UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, path);
}

UClass* skinned_class()
{
    static UClass* cls = find_class(STR("/Script/Engine.SkinnedMeshComponent"));
    return cls;
}

bool skeletal(UObject* component)
{
    UClass* cls = skinned_class();
    return cls && component->IsA(cls);
}

UObject* mesh_of(UObject* component)
{
    return field_object(component, skeletal(component) ? STR("SkeletalMesh") : STR("StaticMesh"));
}

bool shown(UObject* component)
{
    auto* hidden = static_cast<FBoolProperty*>(component->GetPropertyByNameInChain(STR("bHiddenInGame")));
    if (hidden && hidden->GetPropertyValueInContainer(component))
    {
        return false;
    }
    FunctionCall visible(component, STR("IsVisible"));
    return visible.invoke() && visible.get<bool>("ReturnValue").value_or(false);
}

template <class T> T read_component(UObject* component, const wchar_t* function, T fallback)
{
    FunctionCall call(component, function);
    return call.invoke() ? call.get<T>("ReturnValue").value_or(fallback) : fallback;
}

void set_mobility(UObject* component)
{
    FunctionCall call(component, STR("SetMobility"));
    if (call.set<std::uint8_t>("NewMobility", k_movable))
    {
        call.invoke();
    }
}

} // namespace

bool is_tool(UObject* actor)
{
    static UClass* key_item = nullptr;
    static bool looked_up = false;
    if (!looked_up)
    {
        looked_up = true;
        key_item = find_class(STR("/Script/GSS2.KeyItem"));
        if (!key_item)
        {
            log_error("items", "can't find /Script/GSS2.KeyItem; tools in hand won't show");
        }
    }
    return key_item && actor && live_actor(actor) && actor->IsA(key_item);
}

std::vector<FWeakObjectPtr> tool_meshes(UObject* tool)
{
    std::vector<FWeakObjectPtr> out;
    static UClass* mesh_class = find_class(STR("/Script/Engine.MeshComponent"));
    FunctionCall get(tool, STR("K2_GetComponentsByClass"));
    if (!mesh_class || !get.set<UObject*>("ComponentClass", mesh_class) || !get.invoke())
    {
        return out;
    }
    const RawArray found = get.get<RawArray>("ReturnValue").value_or(RawArray{});
    for (std::int32_t i = 0; found.data && i < found.num && out.size() < core::k_max_tool_parts; ++i)
    {
        UObject* component = reinterpret_cast<UObject* const*>(found.data)[i];
        if (component && !component->IsUnreachable() && mesh_of(component) && shown(component))
        {
            out.emplace_back(component);
        }
    }
    return out;
}

bool read_part(UObject* component, const core::Pose& pawn, core::ToolPart& out)
{
    if (!component || component->IsUnreachable() || !shown(component))
    {
        return false;
    }
    UObject* mesh = mesh_of(component);
    if (!mesh)
    {
        return false;
    }
    core::Pose at;
    at.pos = read_component<core::Vec3>(component, STR("K2_GetComponentLocation"), {});
    at.rot = read_component<core::Rot3>(component, STR("K2_GetComponentRotation"), {});
    const core::Vec3 scale = read_component<core::Vec3>(component, STR("K2_GetComponentScale"), {1.f, 1.f, 1.f});
    out = core::part_in_facing(at, scale, pawn);
    out.mesh = narrow(mesh->GetPathName());
    out.skeletal = skeletal(component);
    return true;
}

UObject* spawn_part(UWorld* world, const core::ToolPart& part)
{
    UClass* cls =
        find_class(part.skeletal ? STR("/Script/Engine.SkeletalMeshActor") : STR("/Script/Engine.StaticMeshActor"));
    UObject* mesh = find_or_load_object(part.mesh);
    if (!world || !cls || !mesh)
    {
        return nullptr;
    }
    const FVector loc(0.f, 0.f, 0.f);
    const FRotator rot(0.f, 0.f, 0.f);
    AActor* actor = world->SpawnActor(cls, &loc, &rot);
    if (!actor)
    {
        return nullptr;
    }
    actor->SetActorEnableCollision(false);
    UObject* component = field_object(actor, part.skeletal ? STR("SkeletalMeshComponent") : STR("StaticMeshComponent"));
    if (component)
    {
        set_mobility(component);
        FunctionCall set_mesh(component, part.skeletal ? STR("SetSkeletalMesh") : STR("SetStaticMesh"));
        if (set_mesh.set<UObject*>("NewMesh", mesh))
        {
            set_mesh.invoke();
        }
    }
    return actor;
}

void attach_part(UObject* actor, UObject* puppet, const core::ToolPart& part)
{
    FunctionCall call(actor, STR("K2_AttachToActor"));
    if (call.set<UObject*>("ParentActor", puppet) && call.set<std::uint8_t>("LocationRule", k_snap) &&
        call.set<std::uint8_t>("RotationRule", k_snap) && call.set<std::uint8_t>("ScaleRule", k_keep_world))
    {
        call.invoke();
    }
    place_part(actor, part);
}

void place_part(UObject* actor, const core::ToolPart& part)
{
    FunctionCall location(actor, STR("K2_SetActorRelativeLocation"));
    if (location.set<core::Vec3>("NewRelativeLocation", part.offset) && location.set<bool>("bTeleport", true))
    {
        location.invoke();
    }
    FunctionCall rotation(actor, STR("K2_SetActorRelativeRotation"));
    if (rotation.set<core::Rot3>("NewRelativeRotation", part.rot) && rotation.set<bool>("bTeleport", true))
    {
        rotation.invoke();
    }
    FunctionCall scale(actor, STR("SetActorScale3D"));
    if (scale.set<core::Vec3>("NewScale3D", part.scale))
    {
        scale.invoke();
    }
}

} // namespace gsscoop::game
