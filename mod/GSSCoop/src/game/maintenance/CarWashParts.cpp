#include "CarWashParts.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstdint>
#include <Unreal/UObject.hpp>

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
const LayoutTable k_layout{"car wash",
                           {{L"/Script/GSS2.CarWash", {&k_pressure, &k_max_pressure, &k_used, &k_loss}},
                            {L"/Script/GSS2.CarWashStation", {&k_vehicle, &k_automatic}},
                            {L"/Script/GSS2.WashableCarMesh", {&k_target}}}};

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

std::optional<WashProgress> wash_progress(UObject* car)
{
    UObject* mesh = child_actor(car, STR("WashableCarMesh"));
    const auto target = k_target.get(mesh);
    if (!mesh || !target)
    {
        return std::nullopt;
    }
    FunctionCall call(mesh, STR("GetWashProgress"));
    if (!call.invoke())
    {
        return std::nullopt;
    }
    const auto progress = call.get<float>("ReturnValue");
    return progress ? std::optional<WashProgress>(WashProgress{*progress, *target}) : std::nullopt;
}

} // namespace gsscoop::game
