#pragma once
// Reads and calls on the game's GSSEvents and ruin spawners (docs/systems/events.md). Game thread only.
#include "core/protocol/EventMessages.h"

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class ReplicaSpawner;

// The fields events are read and written by; false and one error line if the game's differ.
bool check_event_layout(std::string_view system);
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
// GSSEvent:FinishEvent at once, skipping the event's own ending.
bool finish_event(RC::Unreal::UObject* event);
// GSSEvent:GetCurrenTime, the clock the event counts with (a loan event counts down the time left).
std::optional<core::EventClock> event_clock(RC::Unreal::UObject* event);
// GSSEvent:SetCurrenTime.
bool set_event_clock(RC::Unreal::UObject* event, const core::EventClock& clock);
// Calls a function whose one input is an FTimeStruct, such as a timer widget's UpdateTimeProgress.
bool call_with_clock(RC::Unreal::UObject* obj, const wchar_t* function, std::string_view param,
                     const core::EventClock& clock);
// Mirrored event classes whose visuals show here (a sandstorm's storm actor), with or without the event.
std::set<std::string> events_showing();
// Takes down what an event of this class shows: EnableSandstorm(false), then destroys the storm actors.
// Returns how many storm actors were removed.
int stop_event_visuals(const std::string& event_class);

// RuinSpawner.SpawnedRuin, if it holds a live ruin
RC::Unreal::UObject* spawned_ruin(RC::Unreal::UObject* spawner);
bool try_spawn_ruin(RC::Unreal::UObject* spawner);

} // namespace gsscoop::game
