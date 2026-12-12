#pragma once
// The station's power, Generator_BP_C.HasElectrocity (docs/systems/world.md, "Station power"). Game thread
// only.
#include <cstdint>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// Brings this game's power to the host's state the way the generator's click does:
// ElectrocityEvent_C:ActivateEvent, which runs GeneratorEvent and powers every Electrocity actor. Without
// that event here, the generator's GeneratorEvent and each actor's EnableElectrocity are called directly.
bool apply_station_power(RC::Unreal::UObject* generator, RC::Unreal::UObject* game_state, std::uint8_t state);

} // namespace gsscoop::game
