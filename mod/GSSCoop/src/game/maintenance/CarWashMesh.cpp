// The car's washable mesh part of CarWashParts.h: its dirt as the game measured it, its look, painting
// it clean and showing the car again once it is washed.
#include "BrushWashHook.h"
#include "CarWashLayout.h"
#include "CarWashParts.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using namespace wash;

// AWashableCarMesh keeps two unreflected floats right after MainMaterialIndex (0x2E4): the dirt left as
// last measured (0x2E8, what GetWashProgress returns) and the dirt measured at the start (0x2EC), read
// from the shipping exe. Two floats from there.
float* dirt_slot(UObject* mesh)
{
    auto* index = static_cast<std::uint8_t*>(k_main_index.address(mesh));
    return index ? reinterpret_cast<float*>(index + sizeof(std::int32_t)) : nullptr;
}

UObject* child_actor(UObject* obj, const wchar_t* component)
{
    return field_object(field_object(obj, component), STR("ChildActor"));
}

constexpr std::uint8_t k_visibility_channel = 3; // ECC_Visibility
constexpr std::uint8_t k_block = 2;              // ECR_Block
constexpr std::uint8_t k_no_collision = 0;       // ECollisionEnabled::NoCollision
constexpr std::uint8_t k_query_and_physics = 3;
constexpr std::uint8_t k_keep_world = 1; // EDetachmentRule::KeepWorld

bool set_visibility(UObject* component, bool visible)
{
    FunctionCall call(component, STR("SetVisibility"));
    return call.set<bool>("bNewVisibility", visible) && call.set<bool>("bPropagateToChildren", true) && call.invoke();
}

bool set_collision(UObject* component, std::uint8_t type)
{
    FunctionCall call(component, STR("SetCollisionEnabled"));
    return call.set<std::uint8_t>("NewType", type) && call.invoke();
}

bool set_material(UObject* component, std::int32_t index, UObject* material)
{
    FunctionCall call(component, STR("SetMaterial"));
    return call.set<std::int32_t>("ElementIndex", index) && call.set<UObject*>("Material", material) && call.invoke();
}

constexpr std::size_t k_batch = 128;

} // namespace

std::optional<WashProgress> wash_progress(UObject* car)
{
    UObject* mesh = child_actor(car, STR("WashableCarMesh"));
    const auto target = k_target.get(mesh);
    float* dirt = dirt_slot(mesh);
    if (!mesh || !target || !dirt || !(dirt[1] > 0.f))
    {
        return std::nullopt;
    }
    return WashProgress{dirt[0], dirt[1], *target, core::wash_percent(dirt[0], dirt[1], *target)};
}

UObject* wash_mesh(UObject* car)
{
    return car ? child_actor(car, STR("WashableCarMesh")) : nullptr;
}

std::size_t replay_strokes(UObject* car, UObject* pistol, float strength, const std::vector<core::WashStroke>& strokes)
{
    UObject* mesh = wash_mesh(car);
    if (!mesh)
    {
        return 0;
    }
    UObject* params = k_params.object(pistol);
    static UObject* library = find_object_as<UObject>(STR("/Script/Engine.Default__KismetMaterialLibrary"));
    const FName name(STR("WahingStrenght"), FNAME_Add); // the game's spelling
    std::optional<float> before;
    if (params && library)
    {
        FunctionCall get(library, STR("GetScalarParameterValue"));
        if (get.set<UObject*>("WorldContextObject", pistol) && get.set<UObject*>("Collection", params) &&
            get.set<FName>("ParameterName", name) && get.invoke())
        {
            before = get.get<float>("ReturnValue");
        }
    }
    const auto set_strength = [&](float value) {
        FunctionCall set(library, STR("SetScalarParameterValue"));
        return set.set<UObject*>("WorldContextObject", pistol) && set.set<UObject*>("Collection", params) &&
               set.set<FName>("ParameterName", name) && set.set<float>("ParameterValue", value) && set.invoke();
    };
    if (before)
    {
        set_strength(strength);
    }
    ModBrushCalls mine;
    std::size_t done = 0;
    FunctionCall call(mesh, STR("ApplyBrushWashes"));
    for (const core::WashStroke& stroke : strokes)
    {
        // The block is never destroyed and the game only reads the array, so it borrows the stroke's points.
        auto* points = const_cast<core::WashPoint*>(stroke.points.data());
        const auto count = static_cast<std::int32_t>(stroke.points.size());
        if (!call.set<RawArray>("WashUvs", RawArray{reinterpret_cast<std::uint8_t*>(points), count, count}) ||
            !call.invoke())
        {
            break;
        }
        ++done;
    }
    if (before)
    {
        set_strength(*before);
    }
    return done;
}

std::optional<core::WashLook> wash_look(UObject* car)
{
    UObject* mesh = child_actor(car, STR("WashableCarMesh"));
    const auto color = k_color.get(mesh);
    const auto coat = k_coat.get(mesh);
    if (!color || !coat)
    {
        return std::nullopt;
    }
    return core::WashLook{color->r, color->g, color->b, color->a, *coat};
}

bool set_wash_look(UObject* car, const core::WashLook& look)
{
    UObject* mesh = child_actor(car, STR("WashableCarMesh"));
    if (!k_color.set(mesh, RawLinearColor{look.red, look.green, look.blue, look.alpha}) || !k_coat.set(mesh, look.coat))
    {
        return false;
    }
    // Once washing started the material already has the old values: the parameters StartWashing sets.
    UObject* mid = k_wash_mid.object(mesh);
    if (!mid)
    {
        return true;
    }
    FunctionCall color(mid, STR("SetVectorParameterValue"));
    bool ok = color.set<FName>("ParameterName", FName(STR("BaseColour"), FNAME_Add)) &&
              color.set<RawLinearColor>("Value", RawLinearColor{look.red, look.green, look.blue, look.alpha}) &&
              color.invoke();
    for (const wchar_t* name : {STR("BareMetal_Brightness"), STR("ClearCoat_amount")})
    {
        FunctionCall scalar(mid, STR("SetScalarParameterValue"));
        ok = scalar.set<FName>("ParameterName", FName(name, FNAME_Add)) && scalar.set<float>("Value", look.coat) &&
             scalar.invoke() && ok;
    }
    return ok;
}

bool measure_wash(UObject* car)
{
    UObject* mesh = child_actor(car, STR("WashableCarMesh"));
    UObject* capture = field_object(mesh, STR("LowResDirtMapCaptureComponent"));
    float* dirt = dirt_slot(mesh);
    if (!capture || !dirt || !(dirt[1] > 0.f) || !FunctionCall(capture, STR("CaptureScene")).invoke())
    {
        return false;
    }
    const float start = dirt[1];
    dirt[1] = 0.f;
    const bool ok = FunctionCall(mesh, STR("CalculateWashProgress")).invoke();
    dirt[1] = start;
    return ok;
}

void prime_wash_mesh(UObject* car)
{
    UObject* mesh = child_actor(car, STR("WashableCarMesh"));
    for (const wchar_t* name :
         {STR("GetMainMaterialIndex"), STR("GetMainMaterial"), STR("GetCachedMainMaterial"), STR("GetWashedMaterial")})
    {
        if (mesh)
        {
            FunctionCall(mesh, name).invoke();
        }
    }
}

std::string show_washed_car(UObject* car)
{
    UObject* wash = child_actor(car, STR("WashableCarMesh"));
    UObject* mid = k_wash_mid.object(wash);
    bool clean = false;
    if (mid)
    {
        FunctionCall dirt(mid, STR("SetScalarParameterValue"));
        clean = dirt.set<FName>("ParameterName", FName(STR("AmountOfDirt"), FNAME_Add)) &&
                dirt.set<float>("Value", 0.f) && dirt.invoke();
    }
    // The reverse of what PutInCar did to the car's own meshes.
    UObject* body = field_object(car, STR("Mesh"));
    FunctionCall block(body, STR("SetCollisionResponseToChannel"));
    if (block.set<std::uint8_t>("Channel", k_visibility_channel) && block.set<std::uint8_t>("NewResponse", k_block))
    {
        block.invoke();
    }
    const bool shown = set_visibility(body, true);
    int parts = 0;
    if (const auto* list = car->GetValuePtrByPropertyNameInChain<RawArray>(STR("VehiclesParts")); list && list->data)
    {
        for (std::int32_t i = 0; i < list->num; ++i)
        {
            UObject* part = reinterpret_cast<UObject* const*>(list->data)[i];
            UObject* mesh = part && !part->IsUnreachable() ? field_object(part, STR("MainMesh")) : nullptr;
            if (mesh && set_visibility(mesh, true))
            {
                set_collision(mesh, k_query_and_physics);
                ++parts;
            }
        }
    }
    UObject* holder = field_object(car, STR("WashableCarMesh"));
    FunctionCall hide(holder, STR("SetHiddenInGame"));
    const bool hidden =
        hide.set<bool>("NewHidden", true) && hide.set<bool>("bPropagateToChildren", true) && hide.invoke();
    UObject* wash_body = field_object(wash, STR("CarWashMesh"));
    set_visibility(wash_body, false);
    set_collision(wash_body, k_no_collision);
    // The body keeps the washing material, now without dirt, as the host's car does.
    bool material = false;
    if (const auto index = k_main_index.get(wash); mid && index)
    {
        material = set_material(body, *index, mid);
        set_material(field_object(child_actor(car, STR("MaskFront")), STR("MainMesh")), *index, mid);
    }
    set_visibility(holder, false);
    FunctionCall detach(car, STR("K2_DetachFromActor"));
    if (detach.set<std::uint8_t>("LocationRule", k_keep_world) &&
        detach.set<std::uint8_t>("RotationRule", k_keep_world) && detach.set<std::uint8_t>("ScaleRule", k_keep_world))
    {
        detach.invoke();
    }
    return std::format("dirt hidden {}, car mesh shown {}, {} parts shown, wash mesh hidden {}, material {}",
                       clean ? "yes" : "no", shown ? "yes" : "no", parts, hidden ? "yes" : "no",
                       material ? "set" : "not set");
}

std::size_t paint_clean(UObject* car, const std::vector<core::WashUv>& points)
{
    UObject* mesh = child_actor(car, STR("WashableCarMesh"));
    ModBrushCalls mine;
    std::size_t done = 0;
    while (mesh && done < points.size())
    {
        const std::size_t n = std::min(k_batch, points.size() - done);
        std::vector<core::WashUv> batch(points.begin() + static_cast<std::ptrdiff_t>(done),
                                        points.begin() + static_cast<std::ptrdiff_t>(done + n));
        FunctionCall call(mesh, STR("ApplyBrushWashes"));
        // The block is never destroyed, so the array can borrow the batch for the call.
        if (!call.set<RawArray>("WashUvs", RawArray{reinterpret_cast<std::uint8_t*>(batch.data()),
                                                    static_cast<std::int32_t>(n), static_cast<std::int32_t>(n)}) ||
            !call.invoke())
        {
            break;
        }
        done += n;
    }
    return done;
}

} // namespace gsscoop::game
