#pragma once
// Reads and calls on the game's GSSEvents and ruin spawners (docs/systems/events.md). Game thread only.
#include "core/protocol/Protocol.h"

#include <optional>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class ReplicaSpawner;

// Events only the host's game starts, whose running copy clients get: short class names.
bool mirrored_event(std::wstring_view class_name);

// AGSSGameState.ActiveEvents, live objects only
std::vector<RC::Unreal::UObject*> active_events(RC::Unreal::UObject* game_state);
// The event's FGSSEventTime; nullopt if it is unreadable or the event has finished.
std::optional<core::RunningEvent> read_event(RC::Unreal::UObject* event);
// GSSFunctionLibrary:SpawnEvent with the host's FGSSEventTime and the local controller.
bool spawn_event(ReplicaSpawner& classes, RC::Unreal::UObject* controller, const core::RunningEvent& event);
// Sets both of the event's times to zero, so its next minute tick finishes it the game's own way.
bool end_event(RC::Unreal::UObject* event);

// RuinSpawner.SpawnedRuin, if it holds a live ruin
RC::Unreal::UObject* spawned_ruin(RC::Unreal::UObject* spawner);
bool try_spawn_ruin(RC::Unreal::UObject* spawner);

} // namespace gsscoop::game
