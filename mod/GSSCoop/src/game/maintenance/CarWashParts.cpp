#include "CarWashParts.h"

#include "BrushWashHook.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<float> k_pressure{L"CurrentWaterPressure"};
const Prop<float> k_max_pressure{L"CurrentMaximumWaterPressure"};
const Prop<float> k_used{L"PressureSinceLastSpawn"};
const Prop<float> k_loss{L"PressureLossPerSecond"};
const Prop<UObject*> k_vehicle{L"CurrentVehicle"};
const Prop<bool> k_automatic{L"CarWashIsAutomatic"};
const Prop<float> k_target{L"CarWashPercentTarget"};
const Prop<bool> k_picked{L"bIsPickedUp"};
const Prop<UObject*> k_mid{L"Mid"};
const Prop<std::int32_t> k_main_index{L"MainMaterialIndex"};
struct RawLinearColor
{
    float r, g, b, a;
};

const Prop<RawLinearColor> k_color{L"CarColor"};
const Prop<float> k_coat{L"RandomCoatVal"};
const Prop<UObject*> k_wash_mid{L"DynamicMaterialForWashing"};
const Prop<RawArray> k_nozzles{L"ValidNozzles"};
const Prop<std::int32_t> k_nozzle_index{L"NozzleIndex"};
const Prop<UObject*> k_params{L"CarWashParamCollection"};
const Prop<float> k_strength{L"WashingStrength"};
const LayoutTable k_layout{
    "car wash",
    {{L"/Script/GSS2.CarWash", {&k_pressure, &k_max_pressure, &k_used, &k_loss}},
     {L"/Script/GSS2.CarWashStation", {&k_vehicle, &k_automatic}},
     {L"/Script/GSS2.CarWashPistol", {&k_picked, &k_mid, &k_nozzles, &k_nozzle_index, &k_params}},
     {L"/Script/GSS2.NozzleData", {&k_strength}},
     {L"/Script/GSS2.WashableCarMesh", {&k_target, &k_main_index, &k_color, &k_coat, &k_wash_mid}}}};

// AWashableCarMesh keeps two unreflected floats right after MainMaterialIndex (0x2E4): the dirt left as
// last measured (0x2E8, what GetWashProgress returns) and the dirt measured at the start (0x2EC), read
// from the shipping exe. Two floats from there.
float* dirt_slot(UObject* mesh)
{
    auto* index = static_cast<std::uint8_t*>(k_main_index.address(mesh));
    return index ? reinterpret_cast<float*>(index + sizeof(std::int32_t)) : nullptr;
}

constexpr std::uint8_t k_task_success = 0; // ETaskResult::TaskSuccess

bool call_float(UObject* obj, const wchar_t* function, const char* param, float value)
{
    FunctionCall call(obj, function);
    return call.set<float>(param, value) && call.invoke();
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

bool check_car_wash_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

std::optional<core::WashPressure> read_pressure(UObject* wash)
{
    const auto pressure = k_pressure.get(wash);
    const auto max = k_max_pressure.get(wash);
    if (!pressure || !max)
    {
        return std::nullopt;
    }
    return core::WashPressure{*pressure, *max};
}

std::optional<float> read_used(UObject* wash)
{
    return k_used.get(wash);
}

bool clear_used(UObject* wash)
{
    return k_used.set(wash, 0.f);
}

std::optional<float> loss_per_second(UObject* wash)
{
    return k_loss.get(wash);
}

bool apply_pressure(UObject* wash, const core::WashPressure& p)
{
    if (p.max > 0.f && !k_max_pressure.set(wash, p.max))
    {
        return false;
    }
    return call_float(wash, STR("SetWaterPressure"), "NewValue", p.pressure);
}

bool use_pump(UObject* wash, float seconds)
{
    return call_float(wash, STR("CarWashUsageNotification"), "DeltaTime", seconds);
}

bool add_used(UObject* wash, float used)
{
    const auto before = k_used.get(wash);
    return before && call_float(wash, STR("SetPressureSinceLastSpawn"), "NewValue", *before + used);
}

UObject* station_car(UObject* station)
{
    return k_vehicle.object(station);
}

bool set_station_car(UObject* station, UObject* car)
{
    return k_vehicle.set(station, car);
}

bool station_automatic(UObject* station)
{
    return k_automatic.get(station).value_or(false);
}

bool finish_wash(UObject* station)
{
    FunctionCall call(station, STR("FinishCarWashGame"));
    return call.set<std::uint8_t>("TaskState", k_task_success) && call.invoke();
}

bool start_machine(UObject* station)
{
    UObject* parts = child_actor(station, STR("AutomaticWashParts"));
    if (!parts)
    {
        return false;
    }
    FunctionCall call(parts, STR("StartAutomaticWashing"));
    return call.invoke();
}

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

std::optional<float> nozzle_strength(UObject* pistol)
{
    const RawArray* nozzles = k_nozzles.ptr(pistol);
    const auto index = k_nozzle_index.get(pistol);
    if (!nozzles || !index || *index < 0 || *index >= nozzles->num || !nozzles->data)
    {
        return std::nullopt;
    }
    UObject* nozzle = reinterpret_cast<UObject* const*>(nozzles->data)[*index];
    return nozzle ? k_strength.get(nozzle) : std::nullopt;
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
    for (const core::WashStroke& stroke : strokes)
    {
        // The block is never destroyed, so the array can borrow the points for the call.
        std::vector<core::WashPoint> points = stroke.points;
        FunctionCall call(mesh, STR("ApplyBrushWashes"));
        if (!call.set<RawArray>("WashUvs", RawArray{reinterpret_cast<std::uint8_t*>(points.data()),
                                                    static_cast<std::int32_t>(points.size()),
                                                    static_cast<std::int32_t>(points.size())}) ||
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

bool put_in_car(UObject* station, UObject* car)
{
    k_vehicle.set(station, nullptr);
    FunctionCall call(station, STR("PutInCar"));
    return call.set<UObject*>("GSSWheeledVehicle", car) && call.invoke();
}

bool start_hand_wash(UObject* station)
{
    return FunctionCall(station, STR("StartNonAutomaticWashing")).invoke();
}

UObject* station_pistol(UObject* station)
{
    return child_actor(station, STR("Pistol"));
}

UObject* pistol_station(UObject* pistol)
{
    const auto* owner = pistol->GetValuePtrByPropertyNameInChain<FWeakObjectPtr>(STR("OwningStation"));
    return owner ? owner->Get() : nullptr;
}

bool pistol_held(UObject* pistol)
{
    const auto* by = pistol ? pistol->GetValuePtrByPropertyNameInChain<FWeakObjectPtr>(STR("HeldByPawn")) : nullptr;
    return k_picked.get(pistol).value_or(false) || (by && by->Get());
}

bool put_down_pistol(UObject* pistol)
{
    return FunctionCall(pistol, STR("PutDown")).invoke();
}

bool relink_pistol(UObject* station)
{
    UObject* pistol = station_pistol(station);
    auto* owner = pistol ? pistol->GetValuePtrByPropertyNameInChain<FWeakObjectPtr>(STR("OwningStation")) : nullptr;
    if (!owner || owner->Get() == station)
    {
        return false;
    }
    *owner = FWeakObjectPtr(station);
    return true;
}

bool shine_car(UObject* pistol, UObject* car, bool on)
{
    UObject* mesh = field_object(child_actor(car, STR("WashableCarMesh")), STR("CarWashMesh"));
    if (!pistol || !mesh)
    {
        return false;
    }
    FunctionCall get(mesh, STR("GetMaterial"));
    if (!get.set<std::int32_t>("ElementIndex", 0) || !get.invoke())
    {
        return false;
    }
    UObject* mid = get.get<UObject*>("ReturnValue").value_or(nullptr);
    if (!mid || !is_a(mid, STR("MaterialInstanceDynamic")))
    {
        return false;
    }
    FunctionCall set(mid, STR("SetScalarParameterValue"));
    if (!set.set<FName>("ParameterName", FName(STR("CarWashSense"), FNAME_Add)) ||
        !set.set<float>("Value", on ? 20.f : 0.f) || !set.invoke())
    {
        return false;
    }
    if (on)
    {
        k_mid.set(pistol, mid);
    }
    return true;
}

void clear_pistol_shine(UObject* pistol)
{
    if (pistol && k_mid.object(pistol))
    {
        k_mid.set(pistol, nullptr);
    }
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

std::string wash_setup_text(UObject* station, UObject* car)
{
    UObject* pistol = station_pistol(station);
    const auto* owner =
        pistol ? pistol->GetValuePtrByPropertyNameInChain<FWeakObjectPtr>(STR("OwningStation")) : nullptr;
    UObject* mesh = child_actor(car, STR("WashableCarMesh"));
    const auto has = [mesh](const wchar_t* name) { return mesh && field_object(mesh, name) ? 1 : 0; };
    return std::format("pistol {}, its station {}, mesh {}, dirt data {}, wash material {}, calc material {}, brush {}",
                       pistol ? 1 : 0,
                       !owner                    ? "unreadable"
                       : owner->Get() == station ? "this one"
                                                 : "none or other",
                       mesh ? 1 : 0, has(STR("RenderTargetData")), has(STR("DynamicMaterialForWashing")),
                       has(STR("DynamicMaterialForCalculating")), has(STR("DynamicBrushMaterialInstance")));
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
