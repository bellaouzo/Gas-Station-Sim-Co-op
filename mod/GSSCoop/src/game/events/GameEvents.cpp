#include "GameEvents.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstddef>
#include <cstdint>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// The sandstorm itself; Event_Sandstorm only rolls when to spawn it and stays blocked on clients.
constexpr const wchar_t* k_mirrored[] = {L"Event_SandstormSpawn_C"};
constexpr const char* k_storm_event = "/Game/Blueprints/Events/Events/Event_SandstormSpawn.Event_SandstormSpawn_C";

constexpr std::int32_t k_max_events = 1000;

struct RawTime
{
    std::int32_t minutes;
    std::int32_t hours;
    std::int32_t days;
    float time_of_day;
};

// FGSSEventTime in UE 4.27. EventsProgress stays an empty array.
struct RawEventTime
{
    UObject* event_class;
    bool enabled;
    RawTime current;
    RawTime max;
    RawArray progress;
};
static_assert(sizeof(RawEventTime) == 0x40);
static_assert(offsetof(RawEventTime, current) == 0x0C);
static_assert(offsetof(RawEventTime, max) == 0x1C);
static_assert(offsetof(RawEventTime, progress) == 0x30);

core::EventClock clock_of(const RawTime& t)
{
    return {t.days, t.hours, t.minutes, t.time_of_day};
}

RawTime raw_of(const core::EventClock& c)
{
    return {c.minutes, c.hours, c.days, c.time_of_day};
}

const Prop<RawEventTime> k_event_time{L"GSSEventTime",
                                      {{L"GSSEventClass", 0x0, 8},
                                       {L"bIsEventEnabled", 0x8, 1},
                                       {L"CurrentTime", offsetof(RawEventTime, current), sizeof(RawTime)},
                                       {L"MaxTime", offsetof(RawEventTime, max), sizeof(RawTime)}}};
// Only Event_SandstormSpawn_C has it.
const Prop<bool> k_finish{L"Finish", Miss::Quiet};
const ArrayLayout k_active_events{L"ActiveEvents", sizeof(UObject*)};
const LayoutTable k_layout{
    "game events", {{L"/Script/GSS2.GSSGameState", {&k_active_events}}, {L"/Script/GSS2.GSSEvent", {&k_event_time}}}};

RawEventTime* event_time(UObject* event)
{
    return k_event_time.ptr(event);
}

std::vector<UObject*> live_actors_of(const wchar_t* class_name)
{
    std::vector<UObject*> found;
    find_all_of(class_name, found);
    std::erase_if(found, [](UObject* a) { return !live_actor(a); });
    return found;
}

} // namespace

bool check_event_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

bool mirrored_event(std::wstring_view class_name)
{
    for (const wchar_t* name : k_mirrored)
    {
        if (class_name == name)
        {
            return true;
        }
    }
    return false;
}

std::vector<UObject*> active_events(UObject* game_state)
{
    std::vector<UObject*> out;
    const RawArray* arr = k_active_events.array(game_state);
    if (!arr || arr->num < 0 || arr->num > k_max_events || arr->num > arr->max || (arr->num > 0 && !arr->data))
    {
        return out;
    }
    for (std::int32_t i = 0; i < arr->num; ++i)
    {
        UObject* e = *reinterpret_cast<UObject* const*>(k_active_events.entry(*arr, i));
        if (e && !e->IsUnreachable() && !e->HasAnyFlags(RF_ClassDefaultObject))
        {
            out.push_back(e);
        }
    }
    return out;
}

std::optional<core::RunningEvent> read_event(UObject* event)
{
    const RawEventTime* t = event_time(event);
    if (!t)
    {
        return std::nullopt;
    }
    if (k_finish.get(event).value_or(false))
    {
        return std::nullopt;
    }
    return core::RunningEvent{class_path(event), clock_of(t->current), clock_of(t->max)};
}

bool spawn_event(ReplicaSpawner& classes, UObject* controller, const core::RunningEvent& event)
{
    UClass* cls = classes.load_class(event.event_class);
    UObject* library = find_object_as<UObject>(STR("/Script/GSS2.Default__GSSFunctionLibrary"));
    if (!cls || !library || !controller)
    {
        return false;
    }
    RawEventTime t{};
    t.event_class = cls;
    t.enabled = true;
    t.current = raw_of(event.current);
    t.max = raw_of(event.max);
    FunctionCall spawn(library, STR("SpawnEvent"));
    return spawn.set<UObject*>("PlayerController", controller) && spawn.set<RawEventTime>("GSSEventTime", t) &&
           spawn.invoke();
}

bool end_event(UObject* event)
{
    RawEventTime* t = event_time(event);
    if (!t)
    {
        return false;
    }
    t->current = RawTime{};
    t->max = RawTime{};
    return true;
}

bool finish_event(UObject* event)
{
    FunctionCall call(event, STR("FinishEvent"));
    return call.invoke();
}

std::optional<core::EventClock> event_clock(UObject* event)
{
    FunctionCall call(event, STR("GetCurrenTime"));
    if (!call.valid() || !call.invoke())
    {
        return std::nullopt;
    }
    const auto t = call.get<RawTime>("ReturnValue");
    return t ? std::optional<core::EventClock>(clock_of(*t)) : std::nullopt;
}

bool set_event_clock(UObject* event, const core::EventClock& clock)
{
    return call_with_clock(event, STR("SetCurrenTime"), "CurrentTime", clock);
}

bool call_with_clock(UObject* obj, const wchar_t* function, std::string_view param, const core::EventClock& clock)
{
    FunctionCall call(obj, function);
    return call.set<RawTime>(param, raw_of(clock)) && call.invoke();
}

std::set<std::string> events_showing()
{
    std::set<std::string> out;
    if (!live_actors_of(STR("P_Sandstorm_BP_C")).empty())
    {
        out.insert(k_storm_event);
    }
    return out;
}

// EnableSandstorm(false) takes the sound mix off; the storm actor it spawned is destroyed here as well,
// since one was seen to stay after it.
int stop_event_visuals(const std::string& event_class)
{
    if (event_class != k_storm_event)
    {
        return 0;
    }
    for (UObject* spawner : live_actors_of(STR("SandstormSpawner_BP_C")))
    {
        if (actor_field(spawner, STR("P_Sandstorm")))
        {
            FunctionCall call(spawner, STR("EnableSandstorm"));
            if (call.set<bool>("Enable", false))
            {
                call.invoke();
            }
        }
    }
    int removed = 0;
    for (UObject* storm : live_actors_of(STR("P_Sandstorm_BP_C")))
    {
        FWeakObjectPtr weak(storm);
        destroy_actor(weak);
        ++removed;
    }
    return removed;
}

UObject* spawned_ruin(UObject* spawner)
{
    return spawner ? actor_field(spawner, STR("SpawnedRuin")) : nullptr;
}

bool try_spawn_ruin(UObject* spawner)
{
    FunctionCall call(spawner, STR("TrySpawnRuin"));
    return call.invoke();
}

} // namespace gsscoop::game
