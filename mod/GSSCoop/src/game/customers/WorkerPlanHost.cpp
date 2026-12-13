// WorkerPlans, host side: a client's hire and schedule actions, and the roster going out.
#include "core/DumpText.h"
#include "core/protocol/ActionMessages.h"
#include "core/protocol/WorkerMessages.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/PropertyText.h"
#include "WorkerPlanRead.h"
#include "WorkerPlans.h"
#include "WorkerRead.h"
#include "WorkerShare.h"
#include "WorkerWidgets.h"

#include <cstring>
#include <format>
#include <optional>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "workers";

core::ActionReply answer(core::ActionStatus status)
{
    return {status, {}, {}};
}

core::ActionReply refuse(const std::string& what)
{
    log_warn(k_system, "refused: " + what);
    return answer(core::ActionStatus::Denied);
}

UObject* manager()
{
    return find_first_of(STR("ShiftsManager"));
}

// A ShiftsManager call with its parameters built the engine's way, so out parameters such as an FText are valid.
class ManagerCall
{
  public:
    explicit ManagerCall(const wchar_t* function) : m_manager(manager())
    {
        m_function = m_manager ? m_manager->GetFunctionByNameInChain(function) : nullptr;
        if (m_function)
        {
            m_parms.emplace(m_function);
        }
    }

    template <class T> ManagerCall& with(std::string_view name, T value)
    {
        FProperty* prop = nullptr;
        if (m_function)
        {
            for (FProperty* p : function_params(m_function))
            {
                if (narrow(p->GetName()) == name)
                {
                    prop = p;
                }
            }
        }
        if (!prop || static_cast<std::size_t>(prop->GetSize()) != sizeof(T))
        {
            m_ok = false;
            return *this;
        }
        std::memcpy(prop->ContainerPtrToValuePtr<void>(m_parms->data()), &value, sizeof(T));
        return *this;
    }

    bool run()
    {
        if (!m_ok || !m_function || !m_manager)
        {
            return false;
        }
        m_manager->ProcessEvent(m_function, m_parms->data());
        return true;
    }

  private:
    UObject* m_manager{};
    UFunction* m_function{};
    std::optional<ParmsBlock> m_parms;
    bool m_ok{true};
};

} // namespace

core::ActionReply WorkerPlans::on_hire(const std::string& pawn_class)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return answer(core::ActionStatus::Denied);
    }
    const std::string name(core::short_path(pawn_class));
    if (!core::is_offered(read_offers(), pawn_class))
    {
        return refuse(std::format("hire {}: it isn't on the offer list", name));
    }
    if (!click_hire_card(pawn_class))
    {
        return refuse(std::format("hire {}: the host's PC hire tab has no card for it (open it once)", name));
    }
    if (core::is_offered(read_offers(), pawn_class))
    {
        return refuse(std::format("hire {}: the game's hire didn't go through (no free bed?)", name));
    }
    log_info(k_system, std::format("hired {} for a client", name));
    return answer(core::ActionStatus::Accepted);
}

core::ActionReply WorkerPlans::on_schedule(core::NetId worker, std::span<const std::uint8_t> args)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return answer(core::ActionStatus::Denied);
    }
    const auto call = core::decode_schedule(args);
    if (!call)
    {
        return answer(core::ActionStatus::BadArgs);
    }
    if (call->op == core::ScheduleOp::PayAll)
    {
        if (!run_widget_handler(RowAction::PayAll, nullptr))
        {
            return refuse("pay all: the host's PC employee tab isn't built (open it once)");
        }
        log_info(k_system, "paid all workers for a client");
        return answer(core::ActionStatus::Accepted);
    }
    UObject* pawn = m_workers.pawn_of(worker);
    UObject* shift = shift_of(pawn);
    if (!pawn || !shift)
    {
        return refuse(std::format("worker {} isn't on the host's roster", worker));
    }
    if (const auto verdict = core::check_schedule(*call, read_plan(shift, pawn)); !verdict.ok)
    {
        return refuse(std::format("worker {}: {}", worker, verdict.reason));
    }
    return run_schedule(*call, pawn, shift);
}

core::ActionReply WorkerPlans::run_schedule(const core::ScheduleCall& call, UObject* pawn, UObject* shift)
{
    const core::WorkerPlan plan = read_plan(shift, pawn);
    const core::NetId id = m_workers.id_of_pawn(pawn);
    const auto slot = static_cast<std::int32_t>(call.slot);
    bool ok = true;
    switch (call.op)
    {
    case core::ScheduleOp::Job:
        if (call.value == core::k_job_none)
        {
            ok = ManagerCall(STR("RemoveTask")).with<UObject*>("EmployeeShift", shift).with("Priority", slot).run();
        }
        else
        {
            const bool active = call.slot < plan.jobs.size() && plan.jobs[call.slot].active;
            ok = ManagerCall(STR("AssignNewEmployeeTask_byTaskEnum"))
                     .with<UObject*>("EmployeeShift", shift)
                     .with("Priority", slot)
                     .with<std::uint8_t>("TaskToAssign", call.value)
                     .with<bool>("bActive", active)
                     .run();
        }
        break;
    case core::ScheduleOp::JobActive:
        ok = ManagerCall(STR("SetAssignedTaskActivationPossibility"))
                 .with<UObject*>("EmployeeShift", shift)
                 .with("TaskPriority", slot)
                 .with<bool>("bNewActiveValue", call.value != 0)
                 .run();
        break;
    case core::ScheduleOp::Shift:
        ok = ManagerCall(STR("SetEmployeeAssignedShift"))
                 .with<UObject*>("EmployeeShift", shift)
                 .with<std::uint8_t>("NewShift", call.value)
                 .run();
        break;
    case core::ScheduleOp::Autopay:
        ok = ManagerCall(STR("SetEmployeeAutopay"))
                 .with<UObject*>("Employee", shift)
                 .with<bool>("bNewAutopayValue", call.value != 0)
                 .run();
        break;
    case core::ScheduleOp::Fire:
        ok = ManagerCall(STR("EmployeeFired")).with<UObject*>("FiredEmployee", pawn).run();
        break;
    case core::ScheduleOp::Pay:
        ok = run_widget_handler(static_cast<RowAction>(static_cast<std::uint8_t>(RowAction::Pay0) + call.value), pawn);
        break;
    case core::ScheduleOp::Resume:
        ok = run_widget_handler(RowAction::Resume, pawn);
        break;
    default:
        ok = false;
        break;
    }
    if (!ok)
    {
        return refuse(std::format("worker {}: the game's call for op {} failed (or the tab for it isn't built)", id,
                                  static_cast<int>(call.op)));
    }
    log_info(k_system, std::format("worker {}: a client changed op {} slot {} to {}", id, static_cast<int>(call.op),
                                   call.slot, call.value));
    m_poll.reset();
    return answer(core::ActionStatus::Accepted);
}

std::vector<core::WorkerPlan> WorkerPlans::read_roster() const
{
    std::vector<core::WorkerPlan> plans;
    for (UObject* shift : owned_shifts())
    {
        UObject* pawn = shift_pawn(shift);
        const core::NetId id = m_workers.id_of_pawn(pawn);
        if (id == core::k_no_entity || plans.size() >= core::k_max_roster_workers)
        {
            continue;
        }
        core::WorkerPlan plan = read_plan(shift, pawn);
        plan.id = id;
        plans.push_back(std::move(plan));
    }
    return plans;
}

void WorkerPlans::send_roster(SyncContext& ctx, bool force)
{
    if (!ctx.session.has_clients() && !force)
    {
        return;
    }
    if (force)
    {
        m_watch.resend();
    }
    if (auto msg = m_watch.observe(read_roster(), ctx.now))
    {
        ctx.out.broadcast(*msg);
        log_info(k_system, std::format("roster sent: {} worker(s)", msg->workers.size()));
    }
}

void WorkerPlans::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    ctx.out.to_player(id, core::WorkerRosterMsg{read_roster()});
}

} // namespace gsscoop::game
