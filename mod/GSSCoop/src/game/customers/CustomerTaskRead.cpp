#include "CustomerTaskRead.h"

#include "CustomerActors.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"

#include <algorithm>
#include <cmath>
#include <Unreal/CoreUObject/UObject/Class.hpp>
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
const Prop<UObject*> k_assistant{L"Assistant", Miss::Quiet};
// TakeFuel_C
const Prop<bool> k_triggered_notification{L"TriggeredNotification"};

} // namespace

void TaskArrivals::install(HookRegistry& hooks, const char* system, std::function<bool()> active)
{
    // The game reruns it every 8 s for a customer in line, so one already queued is marked soon after a start.
    hooks.post(k_cash_start, system, [this, active = std::move(active)](HookCall& call) {
        UObject* task = call.self();
        if (!active() || !task || started(task))
        {
            return;
        }
        std::erase_if(m_started, [](const RC::Unreal::FWeakObjectPtr& w) { return !w.Get(); });
        m_started.emplace_back(task);
    });
}

bool TaskArrivals::started(UObject* task) const
{
    return task &&
           std::ranges::any_of(m_started, [task](const RC::Unreal::FWeakObjectPtr& w) { return w.Get() == task; });
}

void TaskReader::clear()
{
    m_classes.clear();
    m_seen.clear();
}

// A class's address can be given to another class after a map load, so the entry is checked against it.
const TaskReader::TaskClass& TaskReader::task_class(RC::Unreal::UObject* task)
{
    RC::Unreal::UClass* cls = task->GetClassPrivate();
    TaskClass& known = m_classes[cls];
    if (known.cls.Get() != cls)
    {
        known.cls = RC::Unreal::FWeakObjectPtr(cls);
        known.name = narrow(cls->GetName());
        known.fuel = is_a(task, L"TakeFuel_C");
    }
    return known;
}

std::optional<core::CustomerTaskMsg> TaskReader::changed(UObject* pawn, core::NetId id, const EntityRegistry& entities,
                                                         const TaskArrivals& arrivals)
{
    if (!pawn)
    {
        return std::nullopt;
    }
    Seen now;
    const TaskClass* kind = nullptr;
    now.task = k_current_task.object(pawn);
    now.cls = now.task ? now.task->GetClassPrivate() : nullptr;
    if (now.cls)
    {
        kind = &task_class(now.task);
        UObject** assistant = k_assistant.ptr(now.task);
        now.assistant = assistant ? *assistant : nullptr;
        now.arrived = kind->fuel ? k_triggered_notification.get(now.task).value_or(false) : arrivals.started(now.task);
        if (const std::uint8_t* result = k_task_result.ptr(now.task))
        {
            now.result = *result <= core::k_task_result_max ? *result : core::k_task_result_max;
        }
    }
    if (UObject* target = k_target_actor.object(pawn))
    {
        now.target = entities.id_of(target);
    }
    if (const float* fuel = k_fuel_amount.ptr(pawn))
    {
        now.fuel = std::isfinite(*fuel) && *fuel > 0.f && *fuel <= core::k_max_fuel_amount ? *fuel : 0.f;
    }
    const auto [seen, first] = m_seen.try_emplace(id);
    if (!first && seen->second == now)
    {
        return std::nullopt;
    }
    seen->second = now;

    core::CustomerTaskMsg msg;
    msg.id = id;
    msg.task = kind ? kind->name : std::string("None");
    msg.target = now.target;
    msg.result = now.result;
    msg.fuel = now.fuel;
    msg.arrived = now.arrived;
    // A client's puppet (the Serve action) is reported as nobody for now.
    switch (now.cls ? assistant_of(now.task) : Assistant::None)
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
    return msg;
}

std::string target_name(UObject* pawn)
{
    UObject* target = k_target_actor.object(pawn);
    return target ? narrow(target->GetName()) : std::string("none");
}

} // namespace gsscoop::game
