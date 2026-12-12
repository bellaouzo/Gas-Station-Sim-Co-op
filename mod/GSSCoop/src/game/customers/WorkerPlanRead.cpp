#include "WorkerPlanRead.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "WorkerRead.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <Unreal/FMemory.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "workers";
constexpr const wchar_t* k_event_class = L"/Game/Blueprints/Events/Events/Event_NewEmployee.Event_NewEmployee_C";

// FAssignedTasksInfo, 0x58 bytes: TaskType, Task (a soft class), bTaskActive, then two arrays this never touches.
constexpr std::size_t k_task_size = 0x58;
constexpr std::size_t k_task_type = 0x00;
constexpr std::size_t k_task_class = 0x08;
constexpr std::size_t k_task_active = 0x30;

const ArrayLayout k_tasks{
    L"EmployeeTasks",
    k_task_size,
    {{L"TaskType", k_task_type, 1}, {L"Task", k_task_class, sizeof(RawSoftPtr)}, {L"bTaskActive", k_task_active, 1}}};
const Prop<std::uint8_t> k_shift{L"AssignedShift"};
const Prop<bool> k_autopay{L"bAutopay"};
const Prop<std::int32_t> k_priority{L"CurrentTaskPriority"};
const Prop<float> k_owed{L"CurrentMoneyEarned"};
const ArrayLayout k_offers{L"CurrentEmployee", sizeof(RawSoftPtr)};

const LayoutTable k_layout{"worker schedule",
                           {
                               {L"/Script/GSS2.EmployeeShift", {&k_tasks, &k_shift, &k_autopay, &k_priority}},
                               {L"/Script/GSS2.AICharacterBase", {&k_owed}},
                               {k_event_class, {&k_offers}},
                           }};

std::string job_path(const std::uint8_t* entry)
{
    RawSoftPtr soft;
    std::memcpy(&soft, entry + k_task_class, sizeof(soft));
    const std::string path = narrow(soft_ptr_path(soft));
    return path == "None" ? std::string{} : path;
}

core::WorkerJob read_job(const std::uint8_t* entry)
{
    core::WorkerJob job;
    job.task = entry[k_task_type];
    job.active = entry[k_task_active] != 0;
    job.path = job_path(entry);
    return job;
}

// Writes the job into an entry. The two target arrays stay as they are.
void write_job(std::uint8_t* entry, const core::WorkerJob& job)
{
    entry[k_task_type] = job.task;
    entry[k_task_active] = job.active ? 1 : 0;
    RawSoftPtr soft = job.path.empty() ? RawSoftPtr{} : soft_ptr(widen(job.path));
    std::memcpy(entry + k_task_class, &soft, sizeof(soft));
}

UObject* manager()
{
    return find_first_of(STR("ShiftsManager"));
}

} // namespace

bool check_plan_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

core::WorkerPlan read_plan(UObject* shift, UObject* pawn)
{
    core::WorkerPlan plan;
    plan.shift = k_shift.get(shift).value_or(0);
    plan.autopay = k_autopay.get(shift).value_or(false);
    plan.priority = static_cast<std::uint8_t>(std::clamp(k_priority.get(shift).value_or(0), 0, 1));
    plan.owed = std::max(0.f, k_owed.get(pawn).value_or(0.f));
    const RawArray* tasks = k_tasks.array(shift);
    for (std::int32_t i = 0;
         tasks && tasks->data && i < tasks->num && i < static_cast<std::int32_t>(core::k_max_worker_jobs); ++i)
    {
        plan.jobs.push_back(read_job(k_tasks.entry(*tasks, i)));
    }
    return plan;
}

// A worker hired after the join has an empty job list here, often with nothing allocated. The engine's own
// allocator grows it, since the engine frees this array later.
static bool room_for(RawArray& tasks, std::int32_t count)
{
    if (tasks.max >= count)
    {
        return tasks.data != nullptr;
    }
    if (!GMalloc || !*GMalloc)
    {
        return false;
    }
    void* data = (*GMalloc)->Realloc(tasks.data, static_cast<std::size_t>(count) * k_task_size, 8);
    if (!data)
    {
        return false;
    }
    tasks.data = static_cast<std::uint8_t*>(data);
    tasks.max = count;
    return true;
}

bool write_plan(UObject* shift, UObject* pawn, const core::WorkerPlan& want, const core::PlanDiff& diff)
{
    bool ok = true;
    if (diff.shift)
    {
        ok = k_shift.set(shift, want.shift) && ok;
    }
    if (diff.autopay)
    {
        ok = k_autopay.set(shift, want.autopay) && ok;
    }
    if (diff.priority)
    {
        ok = k_priority.set(shift, want.priority) && ok;
    }
    if (diff.owed)
    {
        ok = k_owed.set(pawn, want.owed) && ok;
    }
    RawArray* tasks = k_tasks.array(shift);
    for (std::size_t i = 0; diff.jobs && tasks && i < want.jobs.size(); ++i)
    {
        if (!(diff.jobs & (1u << i)))
        {
            continue;
        }
        if (static_cast<std::int32_t>(i) >= tasks->num)
        {
            if (static_cast<std::int32_t>(i) != tasks->num || !room_for(*tasks, tasks->num + 1))
            {
                ok = false;
                continue;
            }
            std::memset(k_tasks.entry(*tasks, tasks->num), 0, k_task_size);
            ++tasks->num;
        }
        write_job(k_tasks.entry(*tasks, static_cast<std::int32_t>(i)), want.jobs[i]);
    }
    if (tasks && tasks->data && tasks->num > static_cast<std::int32_t>(want.jobs.size()) && diff.jobs)
    {
        tasks->num = static_cast<std::int32_t>(want.jobs.size());
    }
    return ok;
}

bool hire_into_roster(UObject* pawn)
{
    UObject* mgr = manager();
    if (!mgr || !pawn)
    {
        return false;
    }
    FunctionCall call(mgr, STR("EmployeeHired"));
    call.set<UObject*>("Employee", pawn);
    if (!call.invoke())
    {
        log_warn(k_system, "ShiftsManager:EmployeeHired couldn't be called; the worker stays off this game's roster");
        return false;
    }
    return shift_of(pawn) != nullptr;
}

void drop_from_roster(UObject* pawn)
{
    UObject* shift = shift_of(pawn);
    UObject* mgr = manager();
    if (!shift || !mgr)
    {
        return;
    }
    FunctionCall call(mgr, STR("EmployeeFired"));
    call.set<UObject*>("FiredEmployee", pawn);
    if (!call.invoke() || shift_of(pawn))
    {
        erase_owned(shift);
    }
}

std::vector<std::string> read_offers()
{
    std::vector<std::string> out;
    UObject* event = find_first_of(STR("Event_NewEmployee_C"));
    const RawArray* offers = k_offers.array(event);
    for (std::int32_t i = 0; offers && offers->data && i < offers->num && i < 64; ++i)
    {
        RawSoftPtr soft;
        std::memcpy(&soft, k_offers.entry(*offers, i), sizeof(soft));
        if (std::string path = narrow(soft_ptr_path(soft)); !path.empty() && path != "None")
        {
            out.push_back(std::move(path));
        }
    }
    return out;
}

} // namespace gsscoop::game
