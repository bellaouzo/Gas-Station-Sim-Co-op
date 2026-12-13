#include "TankerMarkers.h"

#include "game/engine/AssetLoads.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <format>
#include <string>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "fuel";
const std::string k_marker_class = "/Game/Blueprints/Events/ObjectiveMarker_BP.ObjectiveMarker_BP_C";
// The task's literal arguments (GoToFuelMagazine_C ubergraph, at 2533).
constexpr float k_outline = 1000.f;
constexpr float k_marker = 1000000.f;
constexpr float k_delay = 0.f;

UObject* marker_class()
{
    if (UObject* cls = find_object(k_marker_class))
    {
        return cls;
    }
    return load_blocking(k_marker_class, true);
}

UObject* create_marker(UObject* wheel, UObject* cls)
{
    FunctionCall create(find_object_as<UObject>(STR("/Script/GSS2.Default__GSSFunctionLibrary")),
                        STR("CreateObjectiveMarker"));
    const bool ok = create.set<UObject*>("Instaginator", wheel) && create.set<UObject*>("ObjectiveMarkerClass", cls) &&
                    create.set<RawTransform>("SpawnTransform", RawTransform{}) &&
                    create.set<UObject*>("Actor", wheel) && create.set<float>("Outline", k_outline) &&
                    create.set<float>("Marker", k_marker) && create.set<float>("DelayActivated", k_delay) &&
                    create.invoke();
    return ok ? create.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

} // namespace

bool TankerMarkers::shown(core::NetId tanker) const
{
    const auto it = m_markers.find(tanker);
    return it != m_markers.end() && it->second.actor.Get();
}

void TankerMarkers::show(core::NetId tanker, UObject* magazine, double now)
{
    Marker& m = m_markers[tanker];
    UObject* wheel = field_object(field_object(magazine, STR("FuelWheel")), STR("ChildActor"));
    if (wheel && !class_ready(wheel->GetWorld(), k_marker_class, now))
    {
        return;
    }
    UObject* cls = wheel ? marker_class() : nullptr;
    UObject* marker = cls ? create_marker(wheel, cls) : nullptr;
    if (!marker)
    {
        if (!std::exchange(m.warned, true))
        {
            log_warn(k_system, std::format("host tanker {}: could not mark the station tank's valve ({})", tanker,
                                           !wheel ? "no valve wheel near the host's" : "CreateObjectiveMarker failed"));
        }
        return;
    }
    m.actor = FWeakObjectPtr(marker);
    m.warned = false;
    log_info(k_system, std::format("host tanker {} waits for the valve: objective marker shown", tanker));
}

void TankerMarkers::remove(core::NetId tanker, Marker& m)
{
    if (m.actor.Get())
    {
        log_info(k_system, std::format("host tanker {}: objective marker removed", tanker));
    }
    destroy_actor(m.actor);
}

void TankerMarkers::keep(const std::set<core::NetId>& waiting)
{
    std::erase_if(m_markers, [&](auto& e) {
        if (waiting.contains(e.first))
        {
            return false;
        }
        remove(e.first, e.second);
        return true;
    });
}

void TankerMarkers::clear()
{
    keep({});
    m_singletons.clear();
    m_automatic.reset();
}

bool TankerMarkers::automatic_valve(double now)
{
    FunctionCall owned(m_singletons.find(L"GSSGameState", now), STR("CheckIfFeatureOwned"));
    const bool automatic = owned.set<FName>("FeatureName", FName(STR("Automatic_Valve"), FNAME_Add)) &&
                           owned.invoke() && owned.get<bool>("ReturnValue").value_or(false);
    if (m_automatic != automatic)
    {
        m_automatic = automatic;
        log_info(k_system, automatic ? "the automatic valve is owned here: no fuel delivery marker or notification"
                                     : "the station tank's valve is turned by hand");
    }
    return automatic;
}

} // namespace gsscoop::game
