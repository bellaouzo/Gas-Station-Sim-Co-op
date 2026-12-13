#pragma once
// Reading and driving the car wash in place, for CarWashShare: the pump (ACarWash), the wash stations
// (ACarWashStation) and the washable mesh of a customer car (AWashableCarMesh). Game thread only.
#include "core/protocol/CarWashMessages.h"
#include "core/sync/CarWashSync.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

bool check_car_wash_layout(std::string_view system);

// The pump
std::optional<core::WashPressure> read_pressure(RC::Unreal::UObject* wash);
std::optional<float> read_used(RC::Unreal::UObject* wash); // PressureSinceLastSpawn
bool clear_used(RC::Unreal::UObject* wash);
std::optional<float> loss_per_second(RC::Unreal::UObject* wash);
// Writes the maximum, then SetWaterPressure, which also moves the gauges.
bool apply_pressure(RC::Unreal::UObject* wash, const core::WashPressure& p);
// The game's own per-frame use of the pump, for the given seconds of washing.
bool use_pump(RC::Unreal::UObject* wash, float seconds);
bool add_used(RC::Unreal::UObject* wash, float used);

// A station
RC::Unreal::UObject* station_car(RC::Unreal::UObject* station);
bool set_station_car(RC::Unreal::UObject* station, RC::Unreal::UObject* car);
bool station_automatic(RC::Unreal::UObject* station);
// FinishCarWashGame(TaskSuccess): what the car reaching its wash target calls.
bool finish_wash(RC::Unreal::UObject* station);
// StartAutomaticWashing on the station's machine parts: the brushes, the sequence and its sound.
bool start_machine(RC::Unreal::UObject* station);

// The game's own PutInCar for a car that was only linked to the station, which builds its dirt setup.
bool put_in_car(RC::Unreal::UObject* station, RC::Unreal::UObject* car);
// What the game does to a car its station finished, after PutOutCar (read from the shipping exe): the wash
// material's AmountOfDirt goes to 0, the car's own meshes come back with that material on the body, and the
// wash mesh is hidden. PutOutCar itself only detaches the car, turns its physics on and clears the station;
// on a replica only the detach is done. One line for the log.
std::string show_washed_car(RC::Unreal::UObject* car);
// Sets the station's machine up for a hand wash of its CurrentVehicle (StartNonAutomaticWashing).
bool start_hand_wash(RC::Unreal::UObject* station);
// The pistol child actor of a station, and whether a player holds it.
RC::Unreal::UObject* station_pistol(RC::Unreal::UObject* station);
// The station a pistol belongs to (OwningStation), or null.
RC::Unreal::UObject* pistol_station(RC::Unreal::UObject* pistol);
bool pistol_held(RC::Unreal::UObject* pistol);
// The pistol's put down, as letting it go does.
bool put_down_pistol(RC::Unreal::UObject* pistol);
// Points the pistol back at its station when it lost the link (OwningStation); false if it was fine.
bool relink_pistol(RC::Unreal::UObject* station);
// One line for the log: the pistol's link and the car mesh's dirt setup, to compare host and client.
std::string wash_setup_text(RC::Unreal::UObject* station, RC::Unreal::UObject* car);

// Calls the mesh's material getters, in case they build the wash materials the replica never got.
void prime_wash_mesh(RC::Unreal::UObject* car);

// The shift view on a car: the CarWashSense scalar (20 on, 0 off) on the dynamic material in slot 0 of
// its wash mesh, which the pistol's ShineMaterial sets. That native finds the car through the station's
// first queued customer, which a replica doesn't have. Turning it on also stores the material in the
// pistol's Mid, so the game's StopShiningMaterial turns it off. False when the car has no such material.
bool shine_car(RC::Unreal::UObject* pistol, RC::Unreal::UObject* car, bool on);
// Forgets the material shine_car stored, once the car left.
void clear_pistol_shine(RC::Unreal::UObject* pistol);

// A customer car's wash state as the game last measured it: the dirt left, the dirt at the start, and the
// share of it that may be left when the car counts as washed (CarWashPercentTarget). None until the game
// measured the start.
struct WashProgress
{
    float dirt{};
    float start{};
    float target{};
    std::uint8_t percent{}; // core::wash_percent of the three
};
std::optional<WashProgress> wash_progress(RC::Unreal::UObject* car);
// The car's WashableCarMesh child actor, the one ApplyBrushWashes runs on.
RC::Unreal::UObject* wash_mesh(RC::Unreal::UObject* car);
// The WashingStrength of the pistol's current nozzle; its brushes draw with it.
std::optional<float> nozzle_strength(RC::Unreal::UObject* pistol);
// Draws another player's strokes into the car's dirt with the game's ApplyBrushWashes, one call per stroke
// so each point keeps its brush, with the pistol's strength parameter set to theirs for the calls. The count
// of strokes drawn.
std::size_t replay_strokes(RC::Unreal::UObject* car, RC::Unreal::UObject* pistol, float strength,
                           const std::vector<core::WashStroke>& strokes);
// The car's wash mesh look (CarColor, RandomCoatVal), which StartWashing builds the washing material from.
std::optional<core::WashLook> wash_look(RC::Unreal::UObject* car);
// Writes the look, and into the washing material too if washing already started.
bool set_wash_look(RC::Unreal::UObject* car, const core::WashLook& look);
// Measures the car's dirt now, as the game does only while this machine's player holds a pistol: captures
// its low-res dirt map, then CalculateWashProgress with the start set aside, so the call neither skips
// for want of a pistol nor ends the wash. A synchronous GPU read, so not every frame.
bool measure_wash(RC::Unreal::UObject* car);
// ApplyBrushWashes on the car's washable mesh: the points are cleaned like a spray that hit them.
std::size_t paint_clean(RC::Unreal::UObject* car, const std::vector<core::WashUv>& points);

} // namespace gsscoop::game
