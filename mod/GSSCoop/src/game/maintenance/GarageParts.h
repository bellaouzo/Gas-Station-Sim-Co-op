#pragma once
// Reads and changes on repair cars and car lifts (docs/systems/garage.md). Game thread only.
#include <cstdint>
#include <optional>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// AGSSWheeledVehicle.VehiclesParts, in order; null entries stay in place so indexes match across machines.
std::vector<RC::Unreal::UObject*> car_parts(RC::Unreal::UObject* car);
// core::k_part_* bits (bIsBroken, bNeedsFixing) per entry of car_parts; 0 for a missing part.
std::vector<std::uint8_t> part_states(const std::vector<RC::Unreal::UObject*>& parts);
std::vector<RC::Unreal::UObject*> broken_parts(RC::Unreal::UObject* car);
// AVehiclePart.bReplacementFailed: the last fix of the part was a failed minigame.
bool replacement_failed(RC::Unreal::UObject* part);
// VehiclePart:UpdateVehiclePart, as the game calls it when a part breaks at spawn or a fix ends. True if
// bIsBroken now reads `broken`.
bool set_part_broken(RC::Unreal::UObject* part, bool broken, bool success = true);
// Writes bNeedsFixing, then set_part_broken, so the outline matches both.
bool set_part_state(RC::Unreal::UObject* part, std::uint8_t state);
// The parts this machine's player is repairing now: PartToFix of each live minigame camera.
std::vector<RC::Unreal::UObject*> parts_in_minigames();
// Garage_BP_C outlines the broken parts (LitUpMeshes) while the player holds the highlight key, but looking at
// one and away turns its outline off in the game's own code. Puts the outlines back while the key is held;
// returns how many it put back.
int keep_parts_outlined(RC::Unreal::UObject* garage);
// Collision on or off, so another player's part can't be clicked.
void set_part_clickable(RC::Unreal::UObject* part, bool clickable);
// Every live car lift, and the car on it (ACarLift.CurrentVehicle) or null.
std::vector<RC::Unreal::UObject*> car_lifts();
RC::Unreal::UObject* lift_car(RC::Unreal::UObject* lift);
// Writes CurrentVehicle only, without the game's PutInCar.
bool set_lift_car(RC::Unreal::UObject* lift, RC::Unreal::UObject* car);
std::optional<bool> lift_up(RC::Unreal::UObject* lift);
// CarLift_BP_C.Button (0) or Button1 (1), and which of them `component` is.
RC::Unreal::UObject* lift_button(RC::Unreal::UObject* lift, int index);
std::optional<int> lift_button_index(RC::Unreal::UObject* lift, RC::Unreal::UObject* component);
// CarLift_BP_C:SimpleInteraction, the press of that button by `pawn`.
bool press_lift(RC::Unreal::UObject* lift, RC::Unreal::UObject* pawn, int button);
// Runs the lift's MoveLift timeline up or down and sets bIsLiftedUp, for a lift the game didn't start here.
bool move_lift(RC::Unreal::UObject* lift, bool up);
// The job's start as StartGarageGame shows it: the garage HUD's countdown for `pawn` and the lift's sound.
bool play_countdown(RC::Unreal::UObject* lift, RC::Unreal::UObject* pawn);

} // namespace gsscoop::game
