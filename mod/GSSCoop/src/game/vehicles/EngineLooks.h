#pragma once
// What Digger_BP_C shows of its engine, replayed on a machine that doesn't drive it (docs/systems/vehicles.md).
// The game only runs these on the driver's machine, from possession, input and its own tick. A vehicle
// without the parts or events (Towy) just shows nothing. Game thread only.

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// VehicleMovement GetEngineRotationSpeed.
float read_engine_rpm(RC::Unreal::UObject* vehicle);

// The engine part of ReceivePossessed: lights, engine sound, start sound and exhaust smoke.
void start_engine_look(RC::Unreal::UObject* vehicle);
// StopEngine: lights, sound and smoke off.
void stop_engine_look(RC::Unreal::UObject* vehicle);
void engine_sound_rpm(RC::Unreal::UObject* vehicle, float rpm);
// BoostBlueprintEvent (the turbo sound), or the turbo fading out as StopBoostOnEngineCrash does.
void boost_look(RC::Unreal::UObject* vehicle, bool on);
// EngineCrash without its AddFuel(-2), which the driver's own crash already takes, and without the cool-down
// timeline: the driver's overheat keeps coming in the poses.
void crash_look(RC::Unreal::UObject* vehicle);
// EngineFix: clears bEngineCrashed.
void fix_engine(RC::Unreal::UObject* vehicle);
// EngineColor: exhaust glow, smoke colour and the heat and spark effects for CurrentOverheat.
// The exhaust glow the driver's game shows, 0 when cold.
float read_exhaust_glow(RC::Unreal::UObject* vehicle);
// Puts the driver's glow on the exhaust and the heat haze over it.
void heat_look(RC::Unreal::UObject* vehicle, float glow);
bool has_exhaust_glow(RC::Unreal::UObject* vehicle);
// One step of CoolEngineOnUnposses, which the game runs every 0.1 s after the driver gets out. False once
// the engine is cold.
bool cool_engine(RC::Unreal::UObject* vehicle);

} // namespace gsscoop::game
