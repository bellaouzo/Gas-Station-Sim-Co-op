#pragma once
// A puppet whose player drives a vehicle: hidden in the seat while the vehicle shows its own driver body,
// which the game only shows on the driving machine. Game thread only.
#include <cstdint>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

struct PuppetSeat
{
    RC::Unreal::FWeakObjectPtr vehicle; // the vehicle the puppet sits in
    std::uint32_t shown_parts{};        // driver body parts that were hidden and are shown while it sits
    bool movement_ticked{true};         // CharacterMovement ticked before, and does again on standing up
};

// Attaches the puppet to the vehicle's driver mesh, stops its movement, hides it and shows the vehicle's own
// driver. False if the vehicle has no driver mesh or the attach call fails.
bool sit_in(RC::Unreal::UObject* puppet, RC::Unreal::UObject* vehicle, PuppetSeat& state);
// Undoes sit_in. The caller puts the puppet back where its player stands.
void stand_up(RC::Unreal::UObject* puppet, PuppetSeat& state);

} // namespace gsscoop::game
