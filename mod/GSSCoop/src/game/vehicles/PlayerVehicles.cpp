#include "PlayerVehicles.h"

#include "game/customers/replicas/CarReplicas.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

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
    r.full = bucket_full(vehicle).value_or(false);
    return r;
}

void write_vehicle(UObject* vehicle, const core::VehiclePoseMsg& msg)
{
    // The digger's anim Blueprint reads these every frame for the arm and the cab.
    write_float(vehicle, STR("CurrentHoldDistance"), msg.hold);
    write_float(vehicle, STR("TargetHoldDistance"), msg.target_hold);
    write_float(vehicle, STR("ForwardAxisValue"), msg.forward);
    write_float(vehicle, STR("InputAxisMoveRight"), msg.right);
    if (read_float(vehicle, STR("CurrentOverheat")) != msg.overheat)
    {
        FunctionCall heat(vehicle, STR("SetCurrentOverheat"));
        if (heat.set<float>("NewValue", msg.overheat))
        {
            heat.invoke();
        }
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
