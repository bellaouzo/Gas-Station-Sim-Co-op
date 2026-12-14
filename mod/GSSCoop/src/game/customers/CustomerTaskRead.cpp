#include "CustomerTaskRead.h"

#include "CustomerActors.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"

#include <algorithm>
#include <cmath>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

using RC::Unreal::UObject;

namespace
{

constexpr const char* k_cash_start = "/Game/Blueprints/AI/Humans/Task/GoToCash.GoToCash_C:StartTask";

// AAICharacterBase
const Prop<UObject*> k_current_task{L"CurrentActiveTask"};
const Prop<UObject*> k_target_actor{L"TargetActor"};
const Prop<float> k_fuel_amount{L"FuelAmount"};
// UTaskBase
const Prop<std::uint8_t> k_task_result{L"TaskResult"};
// TakeFuel_C
const Prop<bool> k_triggered_notification{L"TriggeredNotification"};

} // namespace

void TaskArrivals::install(HookRegistry& hooks, const char* system, std::function<bool()> active)
{
    // The game reruns it every 8 s for a customer in line, so one already queued is marked soon after a start.
    hooks.post(k_cash_start, system, [this, active = std::move(active)](HookCall& call) {
        UObject* task = call.self();
        if (!active() || !task || arrived(task))
        {
            return;
        }
        std::erase_if(m_started, [](const RC::Unreal::FWeakObjectPtr& w) { return !w.Get(); });
        m_started.emplace_back(task);
    });
}

bool TaskArrivals::arrived(UObject* task) const
{
    if (!task)
    {
        return false;
    }
    if (is_a(task, L"TakeFuel_C"))
    {
        return k_triggered_notification.get(task).value_or(false);
    }
    return std::ranges::any_of(m_started, [task](const RC::Unreal::FWeakObjectPtr& w) { return w.Get() == task; });
}

core::CustomerTaskMsg read_task(UObject* pawn, core::NetId id, const EntityRegistry& entities,
                                const TaskArrivals& arrivals)
{
    core::CustomerTaskMsg msg;
    msg.id = id;
    msg.task = "None";
    if (!pawn)
    {
        return msg;
    }
    if (UObject* task = k_current_task.object(pawn))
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
        msg.arrived = arrivals.arrived(task);
        if (const std::uint8_t* result = k_task_result.ptr(task))
        {
            msg.result = *result <= core::k_task_result_max ? *result : core::k_task_result_max;
        }
    }
    if (UObject* target = k_target_actor.object(pawn))
    {
        msg.target = entities.id_of(target);
    }
    if (const float* fuel = k_fuel_amount.ptr(pawn))
    {
        msg.fuel = std::isfinite(*fuel) && *fuel > 0.f && *fuel <= core::k_max_fuel_amount ? *fuel : 0.f;
    }
    return msg;
}

std::string target_name(UObject* pawn)
{
    UObject* target = k_target_actor.object(pawn);
    return target ? narrow(target->GetName()) : std::string("none");
}

} // namespace gsscoop::game
