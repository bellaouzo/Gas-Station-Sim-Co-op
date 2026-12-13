#pragma once
// The objective marker that the tanker driver's task (GoToFuelMagazine_C) puts on the station tank's valve
// wheel while it waits for someone to open the valve. Only the host runs that task, so a client makes the
// same CreateObjectiveMarker call for the host's tanker and destroys the marker again. Game thread only.
#include "core/Types.h"
#include "game/engine/CachedObject.h"

#include <map>
#include <optional>
#include <set>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class TankerMarkers
{
  public:
    bool shown(core::NetId tanker) const;
    // Marks the valve wheel of this station tank (FuelMagazine_C) for the tanker. Tried again on the next
    // call while the marker class loads or something is missing.
    void show(core::NetId tanker, RC::Unreal::UObject* magazine, double now);
    // Takes away the marker of every tanker not in waiting.
    void keep(const std::set<core::NetId>& waiting);
    void clear();
    // GSSGameState:CheckIfFeatureOwned(Automatic_Valve): with it the tanker pours on its own, and the task
    // makes no marker.
    bool automatic_valve(double now);

  private:
    struct Marker
    {
        RC::Unreal::FWeakObjectPtr actor;
        bool warned{};
    };

    void remove(core::NetId tanker, Marker& m);

    std::map<core::NetId, Marker> m_markers;
    SingletonCache m_singletons;
    std::optional<bool> m_automatic;
};

} // namespace gsscoop::game
