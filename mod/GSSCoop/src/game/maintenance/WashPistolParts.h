#pragma once
// A car wash pistol (ACarWashPistol) as its holder's game runs it, and another player's shown on this
// machine's copy, for WashPistolShare. Game thread only.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

bool check_wash_pistol_layout(std::string_view system);

// The pawn holding the pistol (HeldByPawn), or null.
RC::Unreal::UObject* pistol_holder(RC::Unreal::UObject* pistol);
// Whether the pistol sprays: the flag PrimaryAction sets and StopFiring clears, which has no property.
std::optional<bool> pistol_firing(RC::Unreal::UObject* pistol);
std::optional<std::uint8_t> pistol_nozzle(RC::Unreal::UObject* pistol);

// Puts ValidNozzles[index] on the pistol as IncrementNozzle does: its mesh and the spray's spread, but not
// the washing strength, which is one value for the whole machine.
bool show_nozzle(RC::Unreal::UObject* pistol, std::uint8_t index);
// The start or end of a spray as PrimaryAction and StopFiring play it, without the firing flag, so the
// pistol's Tick never washes from this machine's camera.
bool show_spray(RC::Unreal::UObject* pistol, bool on);
// The station's hose (FuelCable) ends at the pistol through SetAttachEndTo, which the station's Blueprint
// calls. Ties it if it ends elsewhere, so a moved pistol doesn't leave its hose behind. What it did, or
// empty if it was already tied.
std::string tie_pistol_hose(RC::Unreal::UObject* cable, RC::Unreal::UObject* pistol);

} // namespace gsscoop::game
