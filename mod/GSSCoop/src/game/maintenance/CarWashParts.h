#pragma once
// Reading and driving the car wash in place, for CarWashShare: the pump (ACarWash), the wash stations
// (ACarWashStation) and the washable mesh of a customer car (AWashableCarMesh). Game thread only.
#include "core/sync/CarWashSync.h"

#include <optional>
#include <string_view>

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

// A customer car's wash progress and the progress that counts as clean.
struct WashProgress
{
    float progress{};
    float target{};
};
std::optional<WashProgress> wash_progress(RC::Unreal::UObject* car);

} // namespace gsscoop::game
