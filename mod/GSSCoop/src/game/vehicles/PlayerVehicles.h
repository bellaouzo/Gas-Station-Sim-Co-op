#pragma once
// Reads and calls on a player-driven vehicle (APlayerVehicle; Rudy the digger is Digger_BP_C) that the
// seat lock and the pose stream share (docs/systems/vehicles.md). Game thread only.
#include "core/protocol/VehicleMessages.h"

#include <optional>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

bool is_player_vehicle(RC::Unreal::UObject* obj);
// A player controller possesses it. Other players never possess this machine's copy, so that is the local player.
bool driven_here(RC::Unreal::UObject* vehicle);
// The walking character the local player left to drive it (APlayerVehicle.OriginalCharacter), or null.
RC::Unreal::UObject* original_character(RC::Unreal::UObject* vehicle);
// The mesh the vehicle shows its own driver with (Digger_BP_C.SkeletalMesh, the master pose of the driver's
// body parts), or null for a vehicle without one.
RC::Unreal::UObject* driver_seat(RC::Unreal::UObject* vehicle);
// The anim instance of the vehicle's own mesh (Digger_AnimBP_C on Rudy).
RC::Unreal::UObject* vehicle_anim(RC::Unreal::UObject* vehicle);
// UnPossesPlayerVehicle: the player gets out and walks again.
bool leave_vehicle(RC::Unreal::UObject* vehicle);

// Everything but the sender, vehicle and sequence of a VehiclePoseMsg.
struct VehicleRead
{
    core::Vec3 pos;
    core::Rot3 rot;
    float hold{};
    float target_hold{};
    float forward{};
    float right{};
    float fuel{};
    float overheat{};
    float overheat_limit{};
    float glow{};
    bool full{};
    bool pouring{};
    bool boost{};
    bool crashed{};
};

VehicleRead read_vehicle(RC::Unreal::UObject* vehicle);
// The input axes the anim Blueprint reads, overheat and the sand in the bucket. Not the pose, the arm, or
// the fuel, which VehicleFuelShare keeps.
void write_vehicle(RC::Unreal::UObject* vehicle, const core::VehiclePoseMsg& msg);
// CurrentHoldDistance and TargetHoldDistance, which pose the bucket arm.
void write_arm(RC::Unreal::UObject* vehicle, float hold, float target_hold);
// The digger's pour-out montage, which only the driver's game plays (from its input).
bool play_pour(RC::Unreal::UObject* vehicle);
// Shrinks the sand in the bucket along the montage's SandSize curve, as ScaleSandWhileEmptying does.
void follow_pour_sand(RC::Unreal::UObject* vehicle);

struct VehicleFuel
{
    float level{};
    float capacity{};
};

// The vehicle's ItemInventory: CurrentFuelCapacity and MaxFuelCapacity.
std::optional<VehicleFuel> read_fuel(RC::Unreal::UObject* vehicle);
// InventoryComponent:AddFuel on the vehicle's ItemInventory, the call driving and a jerry can make. It keeps
// the level within the tank.
bool add_fuel(RC::Unreal::UObject* vehicle, float litres);
bool set_fuel_capacity(RC::Unreal::UObject* vehicle, float capacity);

// Physics and the vehicle movement off, so the vehicle only goes where it is put, or back on.
void hold_still(RC::Unreal::UObject* vehicle);
void let_drive(RC::Unreal::UObject* vehicle);

} // namespace gsscoop::game
