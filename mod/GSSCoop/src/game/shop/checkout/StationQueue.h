#pragma once
// Making a replica a queued customer of a station (register or pump), the way the game's own station
// tasks do for a real customer. Game thread only.
#include "core/protocol/Protocol.h"

#include <string>
#include <utility>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;
class ReplicaSpawner;

inline constexpr const char* k_fuel_task = "/Game/Blueprints/AI/Humans/Task/TakeFuel.TakeFuel_C";
inline constexpr const char* k_fuel_task_name = "TakeFuel_C";

// The registered stations of a native class, e.g. STR("/Script/GSS2.FuelStation").
std::vector<std::pair<core::NetId, RC::Unreal::UObject*>> stations_of(const EntityRegistry& entities,
                                                                      const wchar_t* native_class);

// Spawns task_class (outer: the replica) aimed at the station and makes it the replica's current task.
bool give_station_task(ReplicaSpawner& classes, const char* task_class, RC::Unreal::UObject* replica,
                       RC::Unreal::UObject* station);
// True when the replica holds a task aimed at this station.
bool has_station_task(RC::Unreal::UObject* replica, RC::Unreal::UObject* station);

// The station's first queue slot (AInteractableActor.Waypoints), which GetCurrentUser returns.
RC::Unreal::UObject* queue_head(RC::Unreal::UObject* station);
// Puts the replica in that slot, adding it to the queue if the queue is empty.
void put_at_head(RC::Unreal::UObject* station, RC::Unreal::UObject* replica);
// Every queue slot, for logs.
std::string queue_text(RC::Unreal::UObject* station);

// Forced LeaveQueue (as ignored), then clears the replica's task and target.
void leave_station(RC::Unreal::UObject* station, RC::Unreal::UObject* replica);

} // namespace gsscoop::game
