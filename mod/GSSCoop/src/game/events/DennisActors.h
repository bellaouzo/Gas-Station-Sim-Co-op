#pragma once
// Reads and calls on Dennis's pawn (Customer_Denis_C) and its animation Blueprint (Dennis_Animbp_C).
// Game thread only.
#include "core/sync/DennisSync.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// Every live Customer_Denis_C, replicas included, except one tagged RV (SetupForRV) and one being destroyed.
std::vector<RC::Unreal::UObject*> dennis_pawns();

// The pawn behind a DenisSounds call (self) or a Dennis_Animbp_C:PlaySound call (the anim instance).
RC::Unreal::UObject* sound_pawn(RC::Unreal::UObject* self, bool on_pawn);

bool has_controller(RC::Unreal::UObject* pawn);

// The pawn's horizontal speed from CharacterMovement.Velocity, in cm/s.
float ground_speed(RC::Unreal::UObject* pawn);

// Dennis_Animbp_C copies Speed and AiMovementState from the AI controller, and a replica has none, so
// they are written here. False if the fields aren't there.
bool write_gait(RC::Unreal::UObject* pawn, float speed, std::uint8_t movement_state);

// Customer_Denis_C:DenisSounds (on_pawn) or Dennis_Animbp_C:PlaySound, as the host's Dennis called it.
bool play_dennis_sound(RC::Unreal::UObject* pawn, const std::string& sound, bool interrupt, bool on_pawn);

// What Customer_Denis_C:TryThrowBomb checks; nullopt if a field isn't there.
std::optional<core::DennisBombState> read_bomb_state(RC::Unreal::UObject* pawn);

// Customer_Denis_C:ThrowBomb, the throw TryThrowBomb makes. False if he was busy with another montage.
bool throw_bomb(RC::Unreal::UObject* pawn);

} // namespace gsscoop::game
