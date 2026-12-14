#pragma once
// A customer's animation state that the host copies to the client's replica: sitting in its car (the
// game attaches a seated customer to the car) and montages (getting in and out, paying, ...).
// Game thread only.
#include "core/protocol/CustomerMessages.h"

#include <cstdint>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// The fields a client writes on its replicas; false and one error line if the game's differ.
bool check_anim_layout(std::string_view system);

RC::Unreal::UObject* anim_instance(RC::Unreal::UObject* mesh);

// The body animation Blueprint's car state (Vehicle, Ground, bCarEnterFinished) as k_pose_anim_* bits.
std::uint8_t read_anim_flags(RC::Unreal::UObject* pawn);

// AAICharacterBase.MovementType (walking, vehicle, flying). The body animation copies it every update.
std::uint8_t read_movement_type(RC::Unreal::UObject* pawn);

// Client: keeps a pawn's anim flags and MovementType on the host's values. Called every frame, so the
// game's own notifies can't leave them wrong; the fields are found once per pawn and anim instance,
// and only a byte that differs is written.
class AnimStateWriter
{
  public:
    void write(RC::Unreal::UObject* pawn, std::uint8_t flags, std::uint8_t movement_type);

  private:
    RC::Unreal::UObject* current_instance(RC::Unreal::UObject* pawn);

    RC::Unreal::FWeakObjectPtr m_pawn;
    RC::Unreal::FWeakObjectPtr m_mesh;
    RC::Unreal::UObject** m_instance_slot{}; // the mesh's AnimScriptInstance
    RC::Unreal::FWeakObjectPtr m_instance;
    std::uint8_t* m_flags[3]{};
    std::uint8_t* m_movement_type{};
};

// A movement component's Velocity; false if it has none.
bool set_velocity(RC::Unreal::UObject* movement, const core::Vec3& velocity);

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
