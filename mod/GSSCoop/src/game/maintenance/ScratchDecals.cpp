#include "ScratchDecals.h"

#include "core/sync/ToolSync.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game::repair
{
namespace
{

using namespace RC::Unreal;

template <class T> T read_value(UObject* obj, const wchar_t* name, T fallback)
{
    const auto* v = obj ? obj->GetValuePtrByPropertyNameInChain<T>(name) : nullptr;
    return v ? *v : fallback;
}

core::Vec3 actor_scale(UObject* actor)
{
    FunctionCall call(actor, STR("GetActorScale3D"));
    return call.invoke() ? call.get<core::Vec3>("ReturnValue").value_or(core::Vec3{1.f, 1.f, 1.f})
                         : core::Vec3{1.f, 1.f, 1.f};
}

// The material instance the scratch was given: the parent of its dynamic material, or the decal's own.
std::string material_of(UObject* scratch, UObject* decal)
{
    UObject* mid = field_object(scratch, STR("MDI"));
    UObject* material = mid ? field_object(mid, STR("Parent")) : field_object(decal, STR("DecalMaterial"));
    return material ? narrow(material->GetPathName()) : std::string{};
}

} // namespace

std::uint8_t DecalSlots::slot(UObject* scratch)
{
    for (std::size_t i = 0; i < m_slots.size(); ++i)
    {
        if (m_slots[i].Get() == scratch)
        {
            return static_cast<std::uint8_t>(i);
        }
    }
    auto free = std::find_if(m_slots.begin(), m_slots.end(), [](const FWeakObjectPtr& w) { return !w.Get(); });
    if (free != m_slots.end())
    {
        *free = FWeakObjectPtr(scratch);
        return static_cast<std::uint8_t>(free - m_slots.begin());
    }
    if (m_slots.size() >= core::k_max_repair_decals)
    {
        return k_none;
    }
    m_slots.emplace_back(scratch);
    return static_cast<std::uint8_t>(m_slots.size() - 1);
}

std::vector<core::RepairDecal> read_scratches(const core::Pose& car, DecalSlots& slots, std::size_t& skipped)
{
    std::vector<UObject*> found;
    find_all_of(STR("ScratchActor"), found);
    std::vector<core::RepairDecal> out;
    for (UObject* scratch : found)
    {
        UObject* decal = live_actor(scratch) ? field_object(scratch, STR("Decal")) : nullptr;
        if (!decal)
        {
            continue;
        }
        core::Pose at;
        read_pose(scratch, at.pos, at.rot);
        const core::ToolPart part = core::part_in_tool(at, actor_scale(scratch), car);
        const float base = read_value<float>(scratch, STR("BaseHealth"), 0.f);
        const float health = read_value<float>(scratch, STR("CurrentHealth"), base);
        core::RepairDecal d;
        d.slot = slots.slot(scratch);
        d.material = material_of(scratch, decal);
        d.offset = part.offset;
        d.rot = part.rot;
        d.scale = part.scale;
        d.size = read_value<core::Vec3>(decal, STR("DecalSize"), core::Vec3{});
        d.opacity = base > 0.f ? std::clamp(health / base, 0.f, 1.f) : 1.f;
        if (d.slot == DecalSlots::k_none || !d.valid())
        {
            ++skipped;
            continue;
        }
        out.push_back(std::move(d));
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.slot < b.slot; });
    return out;
}

UObject* spawn_scratch(UWorld* world, const core::RepairDecal& decal)
{
    static UClass* cls = find_object_as<UClass>(STR("/Script/Engine.DecalActor"));
    UObject* material = find_or_load_object(decal.material);
    if (!world || !cls || !material)
    {
        return nullptr;
    }
    const FVector loc(0.f, 0.f, 0.f);
    const FRotator rot(0.f, 0.f, 0.f);
    AActor* actor = world->SpawnActor(cls, &loc, &rot);
    UObject* component = actor ? field_object(actor, STR("Decal")) : nullptr;
    if (!component)
    {
        return actor;
    }
    if (auto* size = component->GetValuePtrByPropertyNameInChain<core::Vec3>(STR("DecalSize")))
    {
        *size = decal.size;
    }
    // Sets the material and redraws the decal with the size above.
    FunctionCall set(component, STR("SetDecalMaterial"));
    if (set.set<UObject*>("NewDecalMaterial", material))
    {
        set.invoke();
    }
    FunctionCall dynamic(component, STR("CreateDynamicMaterialInstance"));
    dynamic.invoke();
    set_scratch_opacity(actor, decal.opacity);
    return actor;
}

void set_scratch_opacity(UObject* copy, float opacity)
{
    UObject* component = field_object(copy, STR("Decal"));
    UObject* mid = component ? field_object(component, STR("DecalMaterial")) : nullptr;
    FunctionCall call(mid, STR("SetScalarParameterValue"));
    if (mid && call.set<FName>("ParameterName", FName(STR("Opacity"), FNAME_Add)) && call.set<float>("Value", opacity))
    {
        call.invoke();
    }
}

} // namespace gsscoop::game::repair
