#include "WorkerFreeze.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "workers";

struct RuleDef
{
    std::string_view path;
    std::string_view what;
};

// Every event of a job Blueprint runs through its ubergraph, and the native TaskBase InitializeTask,
// StartTask and TickObject only run when the ubergraph calls them as parents.
constexpr RuleDef k_rules[] = {
    {"/Game/Blueprints/AI/Humans/Employees/Employee_Cash.Employee_Cash_C:ExecuteUbergraph_Employee_Cash",
     "cashier job"},
    {"/Game/Blueprints/AI/Humans/Employees/Employee_Fuel.Employee_Fuel_C:ExecuteUbergraph_Employee_Fuel", "pump job"},
    {"/Game/Blueprints/AI/Humans/Employees/Employee_Cleaning.Employee_Cleaning_C:ExecuteUbergraph_Employee_Cleaning",
     "cleaning job"},
    {"/Game/Blueprints/AI/Humans/Employees/"
     "Employee_RestockShelves.Employee_RestockShelves_C:ExecuteUbergraph_Employee_RestockShelves",
     "restocking job"},
    {"/Game/Blueprints/AI/Humans/Employees/Employee_Garage.Employee_Garage_C:ExecuteUbergraph_Employee_Garage",
     "garage job"},
    {"/Game/Blueprints/AI/Humans/Employees/Employee_IceCreams.Employee_IceCreams_C:ExecuteUbergraph_Employee_IceCreams",
     "ice cream job"},
    {"/Game/Blueprints/AI/Humans/Employees/Employee_Home.Employee_Home_C:ExecuteUbergraph_Employee_Home",
     "off-duty job"},
    {"/Game/Blueprints/AI/Humans/Task/Wait.Wait_C:ExecuteUbergraph_Wait", "worker wait job"},
    // No Blueprint calls these; they can only be skipped if C++ reaches them through ProcessEvent.
    {"/Script/GSS2.EmployeeTask:WorkTime", "worker work time"},
    {"/Script/GSS2.EmployeeShift:TryToPaySalary", "worker wage payment"},
};

bool brain_running(UObject* brain)
{
    FunctionCall call(brain, STR("IsRunning"));
    return call.invoke() && call.get<bool>("ReturnValue").value_or(false);
}

} // namespace

void WorkerFreeze::install(HookRegistry& hooks)
{
    m_rules.clear();
    m_rules.reserve(std::size(k_rules));
    for (const auto& def : k_rules)
    {
        m_rules.push_back(Rule{def.path, def.what});
    }
    // m_rules never grows after this, so the references captured below stay valid.
    for (Rule& rule : m_rules)
    {
        hooks.block(rule.path, k_system, [this, &rule](HookCall&) { return on_call(rule); });
    }
}

void WorkerFreeze::detach()
{
    m_freeze = false;
    m_running = false;
    m_stopped.clear();
}

void WorkerFreeze::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_freeze = ctx.role == core::Role::Client && ctx.suppressed;
    for (Rule& rule : m_rules)
    {
        rule.skipped = 0;
    }
    m_sweep.reset();
    if (m_freeze)
    {
        log_info(k_system, "client: the host's workers are frozen here; their jobs, AI and wages run on the host");
    }
}

void WorkerFreeze::stop()
{
    const bool was_frozen = m_freeze;
    m_freeze = false;
    m_running = false;
    restart_ai();
    if (was_frozen)
    {
        log_info(k_system, "workers are no longer frozen");
    }
}

void WorkerFreeze::tick(SyncContext& ctx)
{
    if (m_running && m_freeze && m_sweep.due(ctx.now))
    {
        stop_ai();
    }
}

bool WorkerFreeze::on_call(Rule& rule)
{
    if (!m_freeze)
    {
        return false;
    }
    if (rule.skipped++ == 0)
    {
        log_info(k_system, std::format("skipped {} ({}); later calls are skipped silently", rule.what, rule.path));
    }
    return true;
}

// The behaviour tree and any move a job started before the freeze would still walk the pawn around.
void WorkerFreeze::stop_ai()
{
    std::erase_if(m_stopped, [](const FWeakObjectPtr& weak) { return weak.Get() == nullptr; });
    std::vector<UObject*> pawns;
    find_all_of(STR("Employee_Base_C"), pawns);
    int stopped = 0;
    for (UObject* pawn : pawns)
    {
        UObject* controller = live_actor(pawn) ? actor_field(pawn, STR("Controller")) : nullptr;
        if (!controller)
        {
            continue;
        }
        FunctionCall(controller, STR("StopMovement")).invoke();
        UObject* brain = field_object(controller, STR("BrainComponent"));
        if (!brain || !brain_running(brain))
        {
            continue;
        }
        FunctionCall(brain, STR("StopLogic")).invoke();
        const bool known = std::any_of(m_stopped.begin(), m_stopped.end(),
                                       [brain](const FWeakObjectPtr& weak) { return weak.Get() == brain; });
        if (!known)
        {
            m_stopped.emplace_back(brain);
        }
        ++stopped;
    }
    if (stopped > 0)
    {
        log_info(k_system, std::format("stopped the AI of {} worker(s), {} in all", stopped, m_stopped.size()));
    }
}

// Only brains still alive in the same world: after a map change the weak pointers are already gone.
void WorkerFreeze::restart_ai()
{
    int restarted = 0;
    for (const FWeakObjectPtr& weak : m_stopped)
    {
        if (UObject* brain = weak.Get())
        {
            FunctionCall(brain, STR("RestartLogic")).invoke();
            ++restarted;
        }
    }
    m_stopped.clear();
    if (restarted > 0)
    {
        log_info(k_system, std::format("restarted the AI of {} worker(s)", restarted));
    }
}

std::string WorkerFreeze::dump() const
{
    if (!m_freeze)
    {
        return {};
    }
    std::uint64_t skipped = 0;
    for (const Rule& rule : m_rules)
    {
        skipped += rule.skipped;
    }
    return std::format("workers: frozen, AI stopped on {}, {} job and wage calls skipped", m_stopped.size(), skipped);
}

} // namespace gsscoop::game
