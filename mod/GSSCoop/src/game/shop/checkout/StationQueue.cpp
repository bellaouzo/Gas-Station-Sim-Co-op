#include "StationQueue.h"

#include "CashRegister.h"
#include "CheckoutLayout.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{

using namespace RC::Unreal;
using namespace cash;

std::vector<std::pair<core::NetId, UObject*>> stations_of(const EntityRegistry& entities, const wchar_t* native_class)
{
    struct Known
    {
        UClass* cls{};
        std::string key;
    };
    static std::map<std::wstring, Known, std::less<>> classes; // native classes never unload
    const std::wstring_view name(native_class);
    auto it = classes.find(name);
    if (it == classes.end())
    {
        it = classes.emplace(name, Known{}).first;
    }
    Known& known = it->second;
    if (!known.cls)
    {
        known.cls = find_object_as<UClass>(native_class);
        known.key = narrow(native_class);
    }
    std::vector<std::pair<core::NetId, UObject*>> out;
    if (!known.cls)
    {
        return out;
    }
    for (const core::NetId id : entities.ids_where(known.key, [&](UObject* obj) { return obj->IsA(known.cls); }))
    {
        if (UObject* obj = entities.actor(id))
        {
            out.emplace_back(id, obj);
        }
    }
    return out;
}

bool give_station_task(ReplicaSpawner& classes, const char* task_class, UObject* replica, UObject* station)
{
    UClass* cls = classes.load_class(task_class);
    UObject* statics = find_object_as<UObject>(STR("/Script/Engine.Default__GameplayStatics"));
    FunctionCall spawn(statics, STR("SpawnObject"));
    UObject* task =
        cls && spawn.set<UObject*>("ObjectClass", cls) && spawn.set<UObject*>("Outer", replica) && spawn.invoke()
            ? spawn.get<UObject*>("ReturnValue").value_or(nullptr)
            : nullptr;
    if (!task)
    {
        return false;
    }
    k_task_customer.set(task, replica);
    call_with_actor(task, STR("SetTaskTargetActor"), "InActor", station);
    k_current_task.set(replica, task);
    k_target_actor.set(replica, station);
    return true;
}

bool has_station_task(UObject* replica, UObject* station)
{
    return k_current_task.object(replica) != nullptr && k_target_actor.object(replica) == station;
}

UObject* queue_head(UObject* station)
{
    const RawArray* slots = k_waypoints.array(station);
    return slots && slots->data && slots->num > 0 ? *reinterpret_cast<UObject* const*>(slots->data) : nullptr;
}

void put_at_head(UObject* station, UObject* replica)
{
    RawArray* slots = k_waypoints.array(station);
    if (slots && slots->data && slots->num > 0)
    {
        *reinterpret_cast<UObject**>(slots->data) = replica;
    }
    else
    {
        call_with_actor(station, STR("AddToQueue"), "AICharacterBase", replica);
    }
}

std::string queue_text(UObject* station)
{
    const RawArray* slots = k_waypoints.array(station);
    std::string queue;
    for (std::int32_t i = 0; slots && slots->data && i < slots->num; ++i)
    {
        UObject* c = *reinterpret_cast<UObject**>(k_waypoints.entry(*slots, i));
        queue += std::format("{}{}", i ? ", " : "", c ? narrow(c->GetName()) : "empty");
    }
    return queue;
}

void leave_station(UObject* station, UObject* replica)
{
    if (station)
    {
        FunctionCall leave(station, STR("LeaveQueue"));
        if (leave.set<UObject*>("AICharacter", replica) && leave.set<std::uint8_t>("TaskState", k_task_ignore) &&
            leave.set<bool>("ForceLeave", true))
        {
            leave.invoke();
        }
    }
    k_current_task.set(replica, nullptr);
    k_target_actor.set(replica, nullptr);
}

} // namespace gsscoop::game
