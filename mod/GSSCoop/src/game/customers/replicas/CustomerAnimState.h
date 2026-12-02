#pragma once
// A customer's animation state that the host copies to the client's replica: sitting in its car (the
// game attaches a seated customer to the car) and montages (getting in and out, paying, ...).
// Game thread only.
#include "core/protocol/Protocol.h"

#include <cstdint>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

RC::Unreal::UObject* anim_instance(RC::Unreal::UObject* mesh);

// The body animation Blueprint's car state (Vehicle, Ground, bCarEnterFinished) as k_pose_anim_* bits.
// The host reads it every pose; the client writes it on the replica every frame, so the two always match.
std::uint8_t read_anim_flags(RC::Unreal::UObject* pawn);
void write_anim_flags(RC::Unreal::UObject* pawn, std::uint8_t flags);

// AAICharacterBase.MovementType (walking, vehicle, flying). The body animation copies it every update.
std::uint8_t read_movement_type(RC::Unreal::UObject* pawn);
void write_movement_type(RC::Unreal::UObject* pawn, std::uint8_t type);

// Host: the customer sits in a car (the game attaches it there while seated).
bool attached_to_car(RC::Unreal::UObject* pawn);
// Client: seat the replica in the replica car the way the host's customer sits, or get it out again.
void seat_in_car(RC::Unreal::UObject* pawn, RC::Unreal::UObject* car);
void leave_car(RC::Unreal::UObject* pawn);

// Host: a montage started on one of the customer's meshes.
core::CustomerMontageMsg describe_montage(core::NetId id, RC::Unreal::UObject* mesh, RC::Unreal::UObject* montage,
                                          float rate, float start);
// Client: plays it on the same mesh of the replica. False if the mesh or montage isn't found.
bool play_montage(RC::Unreal::UObject* pawn, const core::CustomerMontageMsg& msg);

} // namespace gsscoop::game
