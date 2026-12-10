#include "CustomerTaskRead.h"

#include "CustomerActors.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"

#include <cmath>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using RC::Unreal::UObject;

core::CustomerTaskMsg read_task(UObject* pawn, core::NetId id, const EntityRegistry& entities)
{
    core::CustomerTaskMsg msg;
    msg.id = id;
    msg.task = "None";
    if (!pawn)
    {
        return msg;
    }
    if (UObject* task = field_object(pawn, STR("CurrentActiveTask")))
    {
        if (auto* cls = task->GetClassPrivate())
        {
            msg.task = narrow(cls->GetName());
        }
        // A client's puppet (the Serve action) is reported as nobody for now.
        switch (assistant_of(task))
        {
        case Assistant::LocalPlayer:
            msg.assistant = core::k_host_player;
            break;
        case Assistant::Employee:
            msg.assistant = core::k_worker_assistant;
            break;
        default:
            msg.assistant = core::k_no_player;
        }
        if (const auto* result = task->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("TaskResult")))
        {
            msg.result = *result <= core::k_task_result_max ? *result : core::k_task_result_max;
        }
    }
    if (UObject* target = field_object(pawn, STR("TargetActor")))
    {
        msg.target = entities.id_of(target);
    }
    if (const auto* fuel = pawn->GetValuePtrByPropertyNameInChain<float>(STR("FuelAmount")))
    {
        msg.fuel = std::isfinite(*fuel) && *fuel > 0.f && *fuel <= core::k_max_fuel_amount ? *fuel : 0.f;
    }
    return msg;
}

std::string target_name(UObject* pawn)
{
    UObject* target = pawn ? field_object(pawn, STR("TargetActor")) : nullptr;
    return target ? narrow(target->GetName()) : std::string("none");
}

} // namespace gsscoop::game
