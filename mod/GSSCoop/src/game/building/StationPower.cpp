#include "StationPower.h"

#include "game/engine/ActorRead.h"
#include "game/engine/CachedObject.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/events/GameEvents.h"

#include <format>
#include <optional>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "power";
constexpr const wchar_t* k_event_class = L"ElectrocityEvent_C";
constexpr std::int32_t k_max_actors = 20000;
// AGSSGameState
const ArrayLayout k_gameplay_stuffs{L"GameplayStuffs", sizeof(UObject*)};
const ArrayLayout k_placeable_actors{L"PlaceableActors", sizeof(UObject*)};

bool g_told_no_event{};

// What the generator's click finds with GSSFunctionLibrary:GetEventFromClass.
UObject* electrocity_event(UObject* game_state)
{
    for (UObject* event : active_events(game_state))
    {
        if (is_a(event, k_event_class))
        {
            return event;
        }
    }
    return first_live_of(k_event_class);
}

bool generator_event(UObject* generator, bool on)
{
    FunctionCall call(generator, STR("GeneratorEvent"));
    return call.set<bool>("bOn", on) && call.invoke();
}

bool implements(UObject* obj, UObject* interface_class)
{
    UObject* library = find_object_as<UObject>(STR("/Script/Engine.Default__KismetSystemLibrary"));
    FunctionCall call(library, STR("DoesImplementInterface"));
    return call.set<UObject*>("TestObject", obj) && call.set<UObject*>("Interface", interface_class) && call.invoke() &&
           call.get<bool>("ReturnValue").value_or(false);
}

// ElectrocityEvent_C:OnEnergy's loop: EnableElectrocity on every actor of the array with the interface.
int power_actors(UObject* game_state, const ArrayLayout& array, UObject* interface_class, bool on)
{
    const RawArray* arr = array.array(game_state);
    if (!arr || arr->num < 0 || arr->num > k_max_actors || arr->num > arr->max || (arr->num > 0 && !arr->data))
    {
        return 0;
    }
    std::vector<FWeakObjectPtr> actors;
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        actors.emplace_back(*reinterpret_cast<UObject* const*>(array.entry(*arr, i)));
    }
    int powered = 0;
    for (const FWeakObjectPtr& weak : actors)
    {
        UObject* actor = weak.Get();
        if (!live_actor(actor) || !implements(actor, interface_class))
        {
            continue;
        }
        FunctionCall call(actor, STR("EnableElectrocity"));
        if (call.set<bool>("On", on) && call.invoke())
        {
            ++powered;
        }
    }
    return powered;
}

bool apply_directly(UObject* generator, UObject* game_state, bool on)
{
    if (!std::exchange(g_told_no_event, true))
    {
        log_info(k_system, "no ElectrocityEvent_C in this game; the generator and the station's Electrocity actors "
                           "are switched directly");
    }
    if (!generator_event(generator, on))
    {
        return false;
    }
    UObject* interface_class = find_object_as<UObject>(STR("/Script/GSS2.Electrocity"));
    if (!game_state || !interface_class)
    {
        log_warn(k_system, "the game state or the Electrocity interface isn't found; only the generator switched");
        return true;
    }
    const int powered = power_actors(game_state, k_gameplay_stuffs, interface_class, on) +
                        power_actors(game_state, k_placeable_actors, interface_class, on);
    log_info(k_system, std::format("switched {} Electrocity actor(s) {}", powered, on ? "on" : "off"));
    return true;
}

} // namespace

bool apply_station_power(UObject* generator, UObject* game_state, std::uint8_t state)
{
    const bool on = state != 0;
    bool done = false;
    if (UObject* event = electrocity_event(game_state))
    {
        FunctionCall activate(event, STR("ActivateEvent"));
        done = activate.set<bool>("bEventEnabled", on) && activate.invoke() &&
               read_bool_property(generator, STR("HasElectrocity")) == on;
        // ActivateEvent keeps the power on once Electricity is unlocked. The generator's own event still
        // switches it, and the ElectrocityEvent bound to it powers the rest.
        if (!done)
        {
            done = generator_event(generator, on);
        }
        if (done)
        {
            log_info(k_system, std::format("power switched {} through ElectrocityEvent_C", on ? "on" : "off"));
        }
    }
    else
    {
        done = apply_directly(generator, game_state, on);
    }
    if (done && on)
    {
        FunctionCall sound(generator, STR("GeneratorSound"));
        sound.invoke();
    }
    return done;
}

} // namespace gsscoop::game
