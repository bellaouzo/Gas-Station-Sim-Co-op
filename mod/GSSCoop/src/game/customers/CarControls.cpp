#include "CarControls.h"

#include "game/customers/replicas/CarReplicas.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

bool call_with(UObject* car, const wchar_t* function, const char* param, bool value)
{
    if (!car)
    {
        return false;
    }
    FunctionCall call(car, function);
    return call.set<bool>(param, value) && call.invoke();
}

} // namespace

bool set_interact_mode(UObject* car, bool enable)
{
    return call_with(car, STR("VehicleInteractMode"), "bEnable", enable);
}

std::optional<bool> interact_mode(UObject* car)
{
    if (!car)
    {
        return std::nullopt;
    }
    FunctionCall mode(car, STR("GetVehicleInteractMode"));
    return mode.invoke() ? mode.get<bool>("ReturnValue") : std::nullopt;
}

bool park_replica(UObject* car, bool parked)
{
    const bool ok = set_interact_mode(car, parked);
    make_car_inert(car);
    return ok;
}

std::optional<bool> lamps_on(UObject* car)
{
    return car ? read_bool_property(car, STR("LightEnabled")) : std::nullopt;
}

bool set_lamps(UObject* car, bool on)
{
    return call_with(car, STR("EnableLamps"), "Enable", on);
}

bool set_alarm(UObject* car, bool on)
{
    return call_with(car, STR("VehicleAlarm"), "bEnabled", on);
}

std::optional<std::uint8_t> hood_state(UObject* car)
{
    const auto* state = car ? car->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("VehicleHoodState")) : nullptr;
    return state ? std::optional<std::uint8_t>(*state) : std::nullopt;
}

bool set_hood(UObject* car, std::uint8_t state, bool snap)
{
    if (!car)
    {
        return false;
    }
    FunctionCall set(car, STR("SetVehicleHoodState"));
    bool ok = set.set<std::uint8_t>("NewState", state) && set.invoke();
    if (snap)
    {
        FunctionCall move(car, STR("SnapHoodToLocation"));
        ok = move.set<std::uint8_t>("HoodState", state) && move.invoke() && ok;
    }
    return ok;
}

bool toggle_hood(UObject* car)
{
    return car && FunctionCall(car, STR("OnHoodInteraction")).invoke();
}

UObject* hood_of(UObject* car)
{
    UObject* component = car ? field_object(car, STR("MaskFront")) : nullptr;
    UObject* hood = component ? field_object(component, STR("ChildActor")) : nullptr;
    return live_actor(hood) ? hood : nullptr;
}

} // namespace gsscoop::game
