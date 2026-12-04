#pragma once
// Host: the game's queue of special vehicles on their way, AIManager.ComingVehicles. The bus event and a
// truck destroyed with cargo left add to it, and the spawn tick sends what is in it (orders.md). This puts
// a delivery vehicle in it for goods a client ordered, and tells when one spawns. Game thread only.
#include "core/sync/VehicleCall.h"
#include "game/engine/ReplicaSpawn.h"

#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class DeliveryQueue
{
  public:
    // what: "products truck", for logs
    DeliveryQueue(const char* system, const char* class_path, const char* what);

    void want() { m_call.want(); }
    // Every check. Queues the vehicle when wanted and logs when one spawns.
    void tick(RC::Unreal::UObject* game_state, double now);
    // Nothing of this kind is pending any more. Takes our entry out of the queue if it still waits there.
    void cancel(RC::Unreal::UObject* game_state);
    // Why goods may still be pending, for the fallback's log.
    std::string status(double now) const;
    void clear();

  private:
    core::VehicleCall::Seen seen(RC::Unreal::UObject* game_state);
    void queue(RC::Unreal::UObject* game_state, double now);

    const char* m_system;
    std::string m_path;
    std::wstring m_name;
    const char* m_what;
    core::VehicleCall m_call;
    ReplicaSpawner m_loader;
    bool m_told_road{};
    bool m_told_live{};
};

// "ProductsTruck_BP_C, Bus_C", or "empty" / "unreadable", for logs and the order probe.
std::string coming_vehicles_text(RC::Unreal::UObject* ai_manager);
std::string vehicles_to_spawn_text(RC::Unreal::UObject* ai_manager);

} // namespace gsscoop::game
