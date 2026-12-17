#include "CarWashParts.h"

#include "CarWashLayout.h"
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
using namespace wash;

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

} // namespace gsscoop::game
