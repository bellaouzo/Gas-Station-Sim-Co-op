#pragma once
// Calls and reads on an AI car (00_Vehicle_C / GSSWheeledVehicle) that the car syncs share
// (docs/systems/vehicles.md). Game thread only.
#include <cstdint>
#include <optional>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// VehicleInteractMode: a parked car's doors, fuel cap and hood become usable.
bool set_interact_mode(RC::Unreal::UObject* car, bool enable);
// What VehicleInteractMode last set (GetVehicleInteractMode; saved with the vehicle). Nullopt if the
// getter can't be called.
std::optional<bool> interact_mode(RC::Unreal::UObject* car);
// set_interact_mode on a replica, which then stays inert: the call can start the car's movement.
bool park_replica(RC::Unreal::UObject* car, bool parked);

std::optional<bool> lamps_on(RC::Unreal::UObject* car); // 00_Vehicle_C.LightEnabled
bool set_lamps(RC::Unreal::UObject* car, bool on);      // EnableLamps
bool set_alarm(RC::Unreal::UObject* car, bool on);      // VehicleAlarm
// GSSWheeledVehicle.VehicleHoodState, an EVehicleHoodState.
std::optional<std::uint8_t> hood_state(RC::Unreal::UObject* car);
// SetVehicleHoodState; snap also moves the hood there at once (SnapHoodToLocation).
bool set_hood(RC::Unreal::UObject* car, std::uint8_t state, bool snap);
// OnHoodInteraction, what a click on the hood runs: closed or closing starts opening, else closing.
bool toggle_hood(RC::Unreal::UObject* car);
// The hood actor (child actor of MaskFront, a 00_Mask_C), if the car has one.
RC::Unreal::UObject* hood_of(RC::Unreal::UObject* car);

} // namespace gsscoop::game
