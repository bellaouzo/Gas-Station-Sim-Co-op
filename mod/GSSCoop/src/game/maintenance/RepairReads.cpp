#include "RepairReads.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/items/ToolMeshes.h"
#include "GarageParts.h"

#include <algorithm>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FMemory.hpp>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game::repair
{
namespace
{

using namespace RC::Unreal;

const ArrayLayout k_parts_to_hide{L"PartsToHide", sizeof(void*)};

UClass* mesh_class()
{
    static UClass* cls = find_object_as<UClass>(STR("/Script/Engine.MeshComponent"));
    return cls;
}

std::vector<UObject*> mesh_components(UObject* actor)
{
    std::vector<UObject*> out;
    FunctionCall get(actor, STR("K2_GetComponentsByClass"));
    if (!actor || !mesh_class() || !get.set<UObject*>("ComponentClass", mesh_class()) || !get.invoke())
    {
        return out;
    }
    const RawArray found = get.get<RawArray>("ReturnValue").value_or(RawArray{});
    for (std::int32_t i = 0; found.data && i < found.num; ++i)
    {
        UObject* component = reinterpret_cast<UObject* const*>(found.data)[i];
        out.push_back(component && !component->IsUnreachable() ? component : nullptr);
    }
    // The return value is never destroyed (FunctionCall), so the array the engine made for it is freed here.
    if (found.data && GMalloc && *GMalloc)
    {
        (*GMalloc)->Free(found.data);
    }
    return out;
}

// A minigame is read ten times a second and is made of the same components each time, so what only
// depends on the component is kept per place in the list. The weak pointer tells a new component at a
// freed address from the one read before.
bool ghost_mesh(std::size_t slot, UObject* mesh)
{
    static std::vector<std::pair<FWeakObjectPtr, bool>> known;
    if (slot >= known.size())
    {
        known.resize(slot + 1);
    }
    auto& [component, ghost] = known[slot];
    if (component.Get() != mesh)
    {
        component = FWeakObjectPtr(mesh);
        ghost = narrow(mesh->GetName()).find("Ghost") != std::string::npos;
    }
    return ghost;
}

UObject* owner_of(UObject* component)
{
    FunctionCall call(component, STR("GetOwner"));
    return call.invoke() ? call.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::optional<core::HiddenPart> hidden_part(UObject* component, UObject* car, const std::vector<UObject*>& parts)
{
    UObject* owner = owner_of(component);
    if (!owner)
    {
        return std::nullopt;
    }
    core::HiddenPart out;
    out.component = narrow(component->GetName());
    if (owner != car)
    {
        auto it = std::find(parts.begin(), parts.end(), owner);
        if (it == parts.end() || it - parts.begin() >= core::k_hidden_on_car)
        {
            return std::nullopt;
        }
        out.owner = static_cast<std::uint8_t>(it - parts.begin());
    }
    return out.valid() ? std::optional{out} : std::nullopt;
}

std::optional<core::HiddenPart> hidden_slot(std::size_t slot, UObject* component, UObject* car,
                                            const std::vector<UObject*>& parts)
{
    struct Known
    {
        FWeakObjectPtr component;
        FWeakObjectPtr car;
        std::optional<core::HiddenPart> part;
    };
    static std::vector<Known> known;
    if (slot >= core::k_max_repair_hidden * 4)
    {
        return hidden_part(component, car, parts);
    }
    if (slot >= known.size())
    {
        known.resize(slot + 1);
    }
    Known& k = known[slot];
    if (k.component.Get() != component || k.car.Get() != car)
    {
        k = Known{FWeakObjectPtr(component), FWeakObjectPtr(car), hidden_part(component, car, parts)};
    }
    return k.part;
}

} // namespace

UObject* minigame_of(UObject* part)
{
    if (!part)
    {
        return nullptr;
    }
    std::vector<UObject*> cameras;
    find_all_of(STR("MinigameBaseCamera"), cameras);
    for (UObject* camera : cameras)
    {
        if (live_actor(camera) && actor_field(camera, L"PartToFix") == part)
        {
            return camera;
        }
    }
    return nullptr;
}

std::optional<core::RepairReading> read_minigame(UObject* camera, UObject* car, core::NetId vehicle, std::uint8_t part,
                                                 ReadStats& stats)
{
    if (!camera || !car)
    {
        return std::nullopt;
    }
    core::RepairReading out;
    out.vehicle = vehicle;
    out.part = part;
    const auto* kind = camera->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("GarageMingameType"));
    out.kind = kind && *kind <= core::k_max_garage_minigame ? *kind : 0;
    const core::Pose frame = car_pose(car);
    const auto meshes = mesh_components(camera);
    for (std::size_t i = 0; i < meshes.size() && i < core::k_max_repair_meshes; ++i)
    {
        core::RepairMesh mesh;
        mesh.slot = static_cast<std::uint8_t>(i);
        if (!meshes[i] || ghost_mesh(i, meshes[i]) || !read_part(meshes[i], frame, mesh.part))
        {
            continue;
        }
        if (!mesh.part.valid())
        {
            ++stats.skipped;
            continue;
        }
        out.meshes.push_back(std::move(mesh));
    }
    const auto parts = car_parts(car);
    const RawArray* hide = k_parts_to_hide.array(camera);
    for (std::int32_t i = 0; hide && hide->data && i < hide->num && out.hidden.size() < core::k_max_repair_hidden; ++i)
    {
        UObject* component = *reinterpret_cast<UObject**>(k_parts_to_hide.entry(*hide, i));
        if (component && !component->IsUnreachable())
        {
            if (auto hidden = hidden_slot(static_cast<std::size_t>(i), component, car, parts))
            {
                out.hidden.push_back(std::move(*hidden));
            }
        }
    }
    return out;
}

UObject* hidden_component(UObject* car, const core::HiddenPart& hidden)
{
    UObject* owner = car;
    if (hidden.owner != core::k_hidden_on_car)
    {
        const auto parts = car_parts(car);
        owner = hidden.owner < parts.size() ? parts[hidden.owner] : nullptr;
    }
    for (UObject* component : mesh_components(owner))
    {
        if (component && narrow(component->GetName()) == hidden.component)
        {
            return component;
        }
    }
    return nullptr;
}

bool hidden_in_game(UObject* component)
{
    return component && read_bool_property(component, L"bHiddenInGame").value_or(false);
}

void set_hidden_in_game(UObject* component, bool hidden)
{
    FunctionCall call(component, STR("SetHiddenInGame"));
    if (component && call.set<bool>("NewHidden", hidden) && call.set<bool>("bPropagateToChildren", false))
    {
        call.invoke();
    }
}

core::Pose car_pose(UObject* car)
{
    core::Pose out;
    read_pose(car, out.pos, out.rot);
    return out;
}

} // namespace gsscoop::game::repair
