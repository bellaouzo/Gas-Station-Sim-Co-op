#pragma once
// A customer's animation state that the host copies to the client's replica: the in-car flags of the
// body animation Blueprint, and montages (getting in and out of a car, paying, ...). Game thread only.
#include "core/Protocol.h"

#include <cstdint>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

RC::Unreal::UObject* anim_instance(RC::Unreal::UObject* mesh);

// k_pose_in_vehicle / k_pose_car_entered from the pawn's body animation Blueprint.
std::uint8_t read_car_flags(RC::Unreal::UObject* pawn);
void write_car_flags(RC::Unreal::UObject* pawn, std::uint8_t flags);

// Host: a montage started on one of the customer's meshes.
core::CustomerMontageMsg describe_montage(core::NetId id, RC::Unreal::UObject* mesh, RC::Unreal::UObject* montage,
                                          float rate, float start);
// Client: plays it on the same mesh of the replica. False if the mesh or montage isn't found.
bool play_montage(RC::Unreal::UObject* pawn, const core::CustomerMontageMsg& msg);

} // namespace gsscoop::game
