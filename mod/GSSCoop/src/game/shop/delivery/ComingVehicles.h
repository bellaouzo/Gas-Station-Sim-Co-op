#pragma once
// AIManager.ComingVehicles, the game's queue of special vehicles on their way (orders.md): the spawn tick
// sends what is in it, and the PC's delivery status reads it. Game thread only.
#include "game/engine/RawTypes.h"

#include <cstdint>
#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// A TArray header that looks like a real array of pointers.
bool sane_array(const RawArray* arr);
// TArray<TSubclassOf<AGSSWheeledVehicle>>, one UClass* per entry; null if it can't be read.
RawArray* coming_vehicles(RC::Unreal::UObject* ai_manager);
RC::Unreal::UObject* coming_at(const RawArray& arr, std::int32_t i);
// By the class's short name; -1 if absent.
std::int32_t find_coming(const RawArray& arr, const std::wstring& name);
std::int32_t count_coming(const RawArray& arr, const std::wstring& name);
// Grows the array with the engine's own allocator, since the engine frees it later.
bool append_coming(RawArray& arr, RC::Unreal::UObject* cls);
void remove_coming(RawArray& arr, std::int32_t at);

// "ProductsTruck_BP_C, Bus_C", or "empty" / "unreadable", for logs and the order probe.
std::string coming_vehicles_text(RC::Unreal::UObject* ai_manager);
std::string vehicles_to_spawn_text(RC::Unreal::UObject* ai_manager);

} // namespace gsscoop::game
