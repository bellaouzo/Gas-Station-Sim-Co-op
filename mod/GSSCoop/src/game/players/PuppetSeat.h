#pragma once
// A puppet sitting in a vehicle another player drives: attached where the vehicle shows its own driver,
// posed like a customer in its car. Game thread only.
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

struct PuppetSeat
{
    RC::Unreal::FWeakObjectPtr seat; // the vehicle's driver mesh the puppet is attached to
    bool hid_driver{};               // that mesh was visible and is hidden while the puppet sits there
    bool movement_ticked{true};      // CharacterMovement ticked before, and does again on standing up
};

// Attaches the puppet so its body mesh lines up with seat_mesh, stops its movement and hides the vehicle's
// own driver. False if the puppet has no body mesh or the attach call fails.
bool sit_in(RC::Unreal::UObject* puppet, RC::Unreal::UObject* seat_mesh, PuppetSeat& state);
// Undoes sit_in. The caller puts the puppet back where its player stands.
void stand_up(RC::Unreal::UObject* puppet, PuppetSeat& state);

} // namespace gsscoop::game
