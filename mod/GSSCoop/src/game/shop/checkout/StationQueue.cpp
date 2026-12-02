#include "StationQueue.h"

#include "CashRegister.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <string>

namespace gsscoop::game
{

using namespace RC::Unreal;
using namespace cash;

std::vector<std::pair<core::NetId, UObject*>> stations_of(const EntityRegistry& entities, const wchar_t* native_class)
{
    static std::map<std::wstring, UClass*> classes;  // native classes never unload
    UClass*& cls = classes[native_class];
    if (!cls)
    {
        cls = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, native_class);
    }
    std::vector<std::pair<core::NetId, UObject*>> out;
    for (const core::NetId id : entities.ids())
    {
        UObject* obj = entities.actor(id);
        if (obj && cls && obj->IsA(cls))
        {
            out.emplace_back(id, obj);
        }
    }
    return out;
}

bool give_station_task(ReplicaSpawner& classes, const char* task_class, UObject* replica, UObject* station)
{
    UClass* cls = classes.load_class(task_class);
    UObject* statics =
        UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__GameplayStatics"));
    FunctionCall spawn(statics, STR("SpawnObject"));
    UObject* task = cls && spawn.set<UObject*>("ObjectClass", cls) && spawn.set<UObject*>("Outer", replica) &&
                            spawn.invoke()
                        ? spawn.get<UObject*>("ReturnValue").value_or(nullptr)
                        : nullptr;
    if (!task)
    {
        return false;
    }
    set_object(task, STR("AICharacterBase"), replica);
    call_with_actor(task, STR("SetTaskTargetActor"), "InActor", station);
    set_object(replica, STR("CurrentActiveTask"), task);
    set_object(replica, STR("TargetActor"), station);
    return true;
}

bool has_station_task(UObject* replica, UObject* station)
{
    return field_object(replica, STR("CurrentActiveTask")) != nullptr &&
           field_object(replica, STR("TargetActor")) == station;
}

UObject* queue_head(UObject* station)
{
    const auto* slots = station ? station->GetValuePtrByPropertyNameInChain<RawArray>(STR("Waypoints")) : nullptr;
    return slots && slots->data && slots->num > 0 ? *reinterpret_cast<UObject* const*>(slots->data) : nullptr;
}

void put_at_head(UObject* station, UObject* replica)
{
    auto* slots = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("Waypoints"));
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
    const auto* slots = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("Waypoints"));
    std::string queue;
    for (std::int32_t i = 0; slots && slots->data && i < slots->num; ++i)
    {
        UObject* c = *reinterpret_cast<UObject**>(slots->data + static_cast<std::size_t>(i) * k_waypoint_size);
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
    set_object(replica, STR("CurrentActiveTask"), nullptr);
    set_object(replica, STR("TargetActor"), nullptr);
}

} // namespace gsscoop::game
