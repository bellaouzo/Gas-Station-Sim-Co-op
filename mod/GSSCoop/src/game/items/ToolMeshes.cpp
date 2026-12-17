#include "ToolMeshes.h"

#include "core/sync/ToolSync.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstdint>
#include <format>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/FMemory.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::uint8_t k_keep_world = 1; // EAttachmentRule::KeepWorld
constexpr std::uint8_t k_movable = 2;    // EComponentMobility::Movable

// FSingleAnimationPlayData
struct SingleAnimData
{
    UObject* anim_to_play;
    std::uint8_t rest[0x10];
};

const Prop<bool> k_hidden_in_game{L"bHiddenInGame"};
const Prop<std::uint8_t> k_animation_mode{L"AnimationMode"};
const Prop<SingleAnimData> k_animation_data{L"AnimationData", {{L"AnimToPlay", 0x0, 0x8}}};
const LayoutTable k_layout{"tool copies",
                           {{L"/Script/Engine.SceneComponent", {&k_hidden_in_game}},
                            {L"/Script/Engine.SkeletalMeshComponent", {&k_animation_mode, &k_animation_data}}}};

UClass* find_class(const wchar_t* path)
{
    return find_object_as<UClass>(path);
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
    if (k_hidden_in_game.get(component).value_or(false))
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

std::string path_of(UObject* obj)
{
    return obj ? narrow(obj->GetPathName()) : std::string();
}

// The anim Blueprint class in Blueprint mode, or the animation a single-node component plays.
UObject* anim_object(UObject* component)
{
    constexpr std::uint8_t k_single_node = 1; // EAnimationMode::AnimationSingleNode
    const auto mode = k_animation_mode.get(component);
    if (!mode || *mode != k_single_node)
    {
        return field_object(component, STR("AnimClass"));
    }
    FunctionCall instance(component, STR("GetAnimInstance"));
    UObject* single = instance.invoke() ? instance.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    FunctionCall asset(single, STR("GetAnimationAsset"));
    if (single && asset.valid() && asset.invoke())
    {
        if (UObject* playing = asset.get<UObject*>("ReturnValue").value_or(nullptr))
        {
            return playing;
        }
    }
    const SingleAnimData* data = k_animation_data.ptr(component);
    return data ? data->anim_to_play : nullptr;
}

std::string anim_of(UObject* component)
{
    return path_of(anim_object(component));
}

const std::string& kept_path(UObject* obj, FWeakObjectPtr& kept, std::string& path)
{
    if (kept.Get() != obj || (obj && path.empty()))
    {
        kept = obj ? FWeakObjectPtr(obj) : FWeakObjectPtr();
        path = path_of(obj);
    }
    return path;
}

UObject* actor_mesh(UObject* actor, bool skeletal)
{
    return field_object(actor, skeletal ? STR("SkeletalMeshComponent") : STR("StaticMeshComponent"));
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

bool check_tool_mesh_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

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
    // The engine allocated the returned array and nothing else frees it.
    if (found.data && GMalloc && *GMalloc)
    {
        (*GMalloc)->Free(found.data);
    }
    return out;
}

bool read_part(UObject* component, const core::Pose& tool, ToolPartPaths& paths, core::ToolPart& out)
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
    out = core::part_in_tool(at, scale, tool);
    out.mesh = kept_path(mesh, paths.mesh, paths.mesh_path);
    out.skeletal = skeletal(component);
    out.anim = out.skeletal ? kept_path(anim_object(component), paths.anim, paths.anim_path) : std::string();
    return true;
}

bool read_part(UObject* component, const core::Pose& tool, core::ToolPart& out)
{
    ToolPartPaths once;
    return read_part(component, tool, once, out);
}

core::Rot3 view_rotation(UObject* pawn)
{
    FunctionCall call(pawn, STR("GetControlRotation"));
    if (call.invoke())
    {
        if (const auto rot = call.get<core::Rot3>("ReturnValue"))
        {
            return *rot;
        }
    }
    core::Vec3 pos;
    core::Rot3 rot;
    read_pose(pawn, pos, rot);
    return rot;
}

std::string describe_tool(UObject* tool, const std::vector<FWeakObjectPtr>& meshes)
{
    FunctionCall root(tool, STR("K2_GetRootComponent"));
    UObject* root_component = root.invoke() ? root.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    FunctionCall parent(root_component, STR("GetAttachParent"));
    UObject* on = root_component && parent.invoke() ? parent.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    FunctionCall socket(root_component, STR("GetAttachSocketName"));
    const FName socket_name =
        root_component && socket.invoke() ? socket.get<FName>("ReturnValue").value_or(FName()) : FName();
    std::string text = std::format("attached to {} at '{}'", on ? narrow(on->GetName()) : std::string("nothing"),
                                   narrow(socket_name.ToString()));
    for (const auto& weak : meshes)
    {
        UObject* component = weak.Get();
        if (component && skeletal(component))
        {
            const std::string anim = anim_of(component);
            text += std::format("; {} animates with '{}'", narrow(component->GetName()), anim);
        }
    }
    return text;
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
    if (UObject* component = actor_mesh(actor, part.skeletal))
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

bool animate_part(UObject* actor, const core::ToolPart& part)
{
    if (!part.skeletal)
    {
        return true;
    }
    UObject* component = actor_mesh(actor, true);
    if (part.anim.empty())
    {
        // A kept copy may still play what it was given before.
        FunctionCall clear(component, STR("SetAnimClass"));
        if (component && clear.set<UObject*>("NewClass", nullptr))
        {
            clear.invoke();
        }
        return true;
    }
    UObject* anim = find_or_load_object(part.anim);
    if (!component || !anim)
    {
        return false;
    }
    // An anim Blueprint that reads its owner finds a SkeletalMeshActor there; its casts fail and it keeps
    // its defaults, which for a held tool is the idle look.
    if (anim->IsA<UClass>())
    {
        FunctionCall set_class(component, STR("SetAnimClass"));
        if (!set_class.set<UObject*>("NewClass", anim) || !set_class.invoke())
        {
            return false;
        }
        FunctionCall instance(component, STR("GetAnimInstance"));
        return instance.invoke() && instance.get<UObject*>("ReturnValue").value_or(nullptr) != nullptr;
    }
    FunctionCall play(component, STR("PlayAnimation"));
    return play.set<UObject*>("NewAnimToPlay", anim) && play.set<bool>("bLooping", true) && play.invoke();
}

void show_part(UObject* actor, bool skeletal, bool shown)
{
    if (!actor)
    {
        return;
    }
    FunctionCall hide(actor, STR("SetActorHiddenInGame"));
    if (hide.set<bool>("bNewHidden", !shown))
    {
        hide.invoke();
    }
    if (skeletal)
    {
        set_component_tick(actor_mesh(actor, true), shown);
    }
}

core::Box part_bounds(UObject* actor, const core::ToolPart& part)
{
    set_part_scale(actor, part.scale);
    set_world_pose(actor, core::Pose{part.offset, part.rot, {}});
    FunctionCall call(actor, STR("GetActorBounds"));
    if (!call.set<bool>("bOnlyCollidingComponents", false) || !call.invoke())
    {
        return {};
    }
    const core::Vec3 origin = call.get<core::Vec3>("Origin").value_or(core::Vec3{});
    const core::Vec3 extent = call.get<core::Vec3>("BoxExtent").value_or(core::Vec3{});
    return {{origin.x - extent.x, origin.y - extent.y, origin.z - extent.z},
            {origin.x + extent.x, origin.y + extent.y, origin.z + extent.z}};
}

void attach_part(UObject* actor, UObject* puppet)
{
    FunctionCall call(actor, STR("K2_AttachToActor"));
    if (call.set<UObject*>("ParentActor", puppet) && call.set<std::uint8_t>("LocationRule", k_keep_world) &&
        call.set<std::uint8_t>("RotationRule", k_keep_world) && call.set<std::uint8_t>("ScaleRule", k_keep_world))
    {
        call.invoke();
    }
}

void set_part_scale(UObject* actor, const core::Vec3& scale)
{
    FunctionCall call(actor, STR("SetActorScale3D"));
    if (call.set<core::Vec3>("NewScale3D", scale))
    {
        call.invoke();
    }
}

void set_world_pose(UObject* actor, const core::Pose& at)
{
    FunctionCall call(actor, STR("K2_SetActorLocationAndRotation"));
    if (call.set<core::Vec3>("NewLocation", at.pos) && call.set<core::Rot3>("NewRotation", at.rot) &&
        call.set<bool>("bTeleport", true))
    {
        call.invoke();
    }
}

} // namespace gsscoop::game
