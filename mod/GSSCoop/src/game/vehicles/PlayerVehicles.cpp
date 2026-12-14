#include "PlayerVehicles.h"

#include "EngineLooks.h"
#include "game/customers/replicas/CarReplicas.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::FName;
using RC::Unreal::UObject;

constexpr const wchar_t* k_pour_montage =
    STR("/Game/Assets/Characters/Props/Digger_SK/animation/Digger_pourout_anim_Montage.Digger_pourout_anim_Montage");

float* float_field(UObject* obj, const wchar_t* name)
{
    return obj ? obj->GetValuePtrByPropertyNameInChain<float>(name) : nullptr;
}

float read_float(UObject* obj, const wchar_t* name)
{
    const float* v = float_field(obj, name);
    return v ? *v : 0.f;
}

void write_float(UObject* obj, const wchar_t* name, float value)
{
    if (float* v = float_field(obj, name))
    {
        *v = value;
    }
}

bool call_bool(UObject* obj, const wchar_t* function, const char* param, bool value)
{
    FunctionCall call(obj, function);
    return call.set<bool>(param, value) && call.invoke();
}

std::optional<bool> bucket_full(UObject* vehicle)
{
    FunctionCall get(vehicle, STR("GetIsFull"));
    if (!get.valid() || !get.invoke())
    {
        return std::nullopt;
    }
    return get.get<bool>("ReturnValue");
}

UObject* inventory(UObject* vehicle)
{
    return field_object(vehicle, STR("ItemInventory"));
}

} // namespace

UObject* vehicle_anim(UObject* vehicle)
{
    FunctionCall get(field_object(vehicle, STR("Mesh")), STR("GetAnimInstance"));
    if (!get.valid() || !get.invoke())
    {
        return nullptr;
    }
    return get.get<UObject*>("ReturnValue").value_or(nullptr);
}

bool is_player_vehicle(UObject* obj)
{
    return obj && is_a(obj, STR("PlayerVehicle"));
}

bool driven_here(UObject* vehicle)
{
    UObject* controller = actor_field(vehicle, STR("Controller"));
    return controller && is_a(controller, STR("PlayerController"));
}

UObject* original_character(UObject* vehicle)
{
    return actor_field(vehicle, STR("OriginalCharacter"));
}

UObject* driver_seat(UObject* vehicle)
{
    return field_object(vehicle, STR("SkeletalMesh"));
}

bool leave_vehicle(UObject* vehicle)
{
    return vehicle && FunctionCall(vehicle, STR("UnPossesPlayerVehicle")).invoke();
}

VehicleRead read_vehicle(UObject* vehicle)
{
    VehicleRead r;
    read_pose(vehicle, r.pos, r.rot);
    r.hold = read_float(vehicle, STR("CurrentHoldDistance"));
    r.target_hold = read_float(vehicle, STR("TargetHoldDistance"));
    r.forward = read_float(vehicle, STR("ForwardAxisValue"));
    r.right = read_float(vehicle, STR("InputAxisMoveRight"));
    r.fuel = read_float(inventory(vehicle), STR("CurrentFuelCapacity"));
    r.overheat = read_float(vehicle, STR("CurrentOverheat"));
    r.overheat_limit = read_float(vehicle, STR("OverheatLimit"));
    r.glow = read_exhaust_glow(vehicle);
    r.full = bucket_full(vehicle).value_or(false);
    r.pouring = read_bool_property(vehicle, STR("bPlayingEmptyingMontage")).value_or(false);
    r.boost = read_bool_property(vehicle, STR("bIsBoostActive")).value_or(false);
    r.crashed = read_bool_property(vehicle, STR("bEngineCrashed")).value_or(false);
    return r;
}

void write_arm(UObject* vehicle, float hold, float target_hold)
{
    // The digger's anim Blueprint reads these every frame for the arm.
    write_float(vehicle, STR("CurrentHoldDistance"), hold);
    write_float(vehicle, STR("TargetHoldDistance"), target_hold);
}

bool play_pour(UObject* vehicle)
{
    UObject* anim = vehicle_anim(vehicle);
    UObject* montage = find_object(std::wstring_view(k_pour_montage));
    if (!anim || !montage)
    {
        return false;
    }
    FunctionCall play(anim, STR("Montage_Play"));
    return play.set<UObject*>("MontageToPlay", montage) && play.set<float>("InPlayRate", 1.f) &&
           play.set<bool>("bStopAllMontages", true) && play.invoke();
}

void follow_pour_sand(UObject* vehicle)
{
    FunctionCall curve(vehicle_anim(vehicle), STR("GetCurveValue"));
    if (!curve.set<FName>("CurveName", FName(STR("SandSize"), RC::Unreal::FNAME_Add)) || !curve.invoke())
    {
        return;
    }
    const float size = curve.get<float>("ReturnValue").value_or(1.f);
    FunctionCall scale(field_object(vehicle, STR("SM_Digger_Sand")), STR("SetRelativeScale3D"));
    if (scale.set<core::Vec3>("NewScale3D", core::Vec3{size, 1.f, size}))
    {
        scale.invoke();
    }
}

void write_vehicle(UObject* vehicle, const core::VehiclePoseMsg& msg)
{
    // The digger's anim Blueprint reads these every frame for the cab.
    write_float(vehicle, STR("ForwardAxisValue"), msg.forward);
    write_float(vehicle, STR("InputAxisMoveRight"), msg.right);
    if (read_float(vehicle, STR("CurrentOverheat")) != msg.overheat)
    {
        FunctionCall heat(vehicle, STR("SetCurrentOverheat"));
        if (heat.set<float>("NewValue", msg.overheat))
        {
            heat.invoke();
        }
        // EngineColor reads the field, and the setter may leave a vehicle nobody possesses alone.
        write_float(vehicle, STR("CurrentOverheat"), msg.overheat);
    }
    const bool full = (msg.flags & core::k_drive_full) != 0;
    if (const auto here = bucket_full(vehicle); here && *here != full)
    {
        call_bool(vehicle, STR("SetIsFull"), "bNewValue", full);
        call_bool(vehicle, STR("ShowSand"), "bShowSand", full);
    }
}

std::optional<VehicleFuel> read_fuel(UObject* vehicle)
{
    UObject* inv = inventory(vehicle);
    const float* level = float_field(inv, STR("CurrentFuelCapacity"));
    const float* capacity = float_field(inv, STR("MaxFuelCapacity"));
    if (!level || !capacity)
    {
        return std::nullopt;
    }
    return VehicleFuel{*level, *capacity};
}

bool add_fuel(UObject* vehicle, float litres)
{
    FunctionCall call(inventory(vehicle), STR("AddFuel"));
    return call.set<float>("Amount", litres) && call.invoke();
}

bool set_fuel_capacity(UObject* vehicle, float capacity)
{
    float* field = float_field(inventory(vehicle), STR("MaxFuelCapacity"));
    if (!field)
    {
        return false;
    }
    *field = capacity;
    return true;
}

void hold_still(UObject* vehicle)
{
    make_car_inert(vehicle);
}

void let_drive(UObject* vehicle)
{
    if (UObject* root = field_object(vehicle, STR("RootComponent")))
    {
        call_bool(root, STR("SetSimulatePhysics"), "bSimulate", true);
    }
    if (UObject* movement = field_object(vehicle, STR("VehicleMovement")))
    {
        set_component_tick(movement, true);
        call_bool(movement, STR("Activate"), "bReset", false);
    }
}

} // namespace gsscoop::game
