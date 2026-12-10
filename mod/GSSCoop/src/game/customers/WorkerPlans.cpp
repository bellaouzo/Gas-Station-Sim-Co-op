#include "WorkerPlans.h"

#include "core/DumpText.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "WorkerPlanRead.h"
#include "WorkerRead.h"
#include "WorkerShare.h"
#include "WorkerWidgets.h"

#include <format>
#include <string>
#include <Unreal/Core/Containers/FString.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "workers";
// ESelectInfo::Direct: the combo box was set by code, not by the player.
constexpr std::uint8_t k_select_direct = 3;

constexpr const char* k_pc = "/Game/NewUI/PC/PcTabs/PC_Employe.PC_Employe_C:";
constexpr const char* k_row = "/Game/Blueprints/Widgets/Schedule/WBP_ScheduleEmployee.WBP_ScheduleEmployee_C:";
constexpr const char* k_card = "/Game/NewUI/WBP_OwnedEmployee_New.WBP_OwnedEmployee_New_C:";

std::string text_param(HookCall& call, std::string_view name)
{
    const FString* text = call.param<FString>(name);
    if (!text || text->Len() <= 0)
    {
        return {};
    }
    return narrow(std::wstring_view(**text, static_cast<std::size_t>(text->Len())));
}

bool programmatic(HookCall& call)
{
    return call.get<std::uint8_t>("SelectionType").value_or(0) == k_select_direct;
}

} // namespace

WorkerPlans::WorkerPlans(PlayerActions& actions, WorkerShare& workers, Notices& notices)
    : m_actions(actions), m_workers(workers), m_notices(notices)
{
    workers.before_gone([this](UObject* pawn) { drop_pawn(pawn); });
}

void WorkerPlans::install(HookRegistry& hooks)
{
    hook_widgets(hooks);
    m_actions.handle(core::k_action_hire, [this](core::PlayerId, core::NetId, std::span<const std::uint8_t> args) {
        const auto pawn_class = core::decode_hire(args);
        return pawn_class ? on_hire(*pawn_class) : core::ActionReply{core::ActionStatus::BadArgs, {}, {}};
    });
    m_actions.handle(core::k_action_schedule,
                     [this](core::PlayerId, core::NetId worker, std::span<const std::uint8_t> args) {
                         return on_schedule(worker, args);
                     });
}

void WorkerPlans::hook_widgets(HookRegistry& hooks)
{
    const std::string row = k_row;
    const std::string pc = k_pc;
    const std::string pre = "BndEvt__WBP_ScheduleEmployee_";
    const std::string post = "__DelegateSignature";
    const std::string changed = "_OnCheckBoxComponentStateChanged" + post;
    const std::string selected = "_OnSelectionChangedEvent" + post;
    hooks.block(pc + "Clicked Employee", k_system, [this](HookCall& c) { return on_hire_click(c); });
    hooks.block(row + pre + "FirstJob_Picker_K2Node_ComponentBoundEvent_0" + selected, k_system,
                [this](HookCall& c) { return on_job_picked(c, 0); });
    hooks.block(row + pre + "SecondJob_Picker_K2Node_ComponentBoundEvent_2" + selected, k_system,
                [this](HookCall& c) { return on_job_picked(c, 1); });
    hooks.block(row + "GamePadSelectionChangedFirstJob", k_system, [this](HookCall& c) { return on_job_picked(c, 0); });
    hooks.block(row + "GamePadSelectionChangedSecondJob", k_system,
                [this](HookCall& c) { return on_job_picked(c, 1); });
    hooks.block(row + pre + "FirstJob_CheckBox_K2Node_ComponentBoundEvent_3" + changed, k_system,
                [this](HookCall& c) { return on_job_checked(c, 0); });
    hooks.block(row + pre + "SecondJob_CheckBox_K2Node_ComponentBoundEvent_1" + changed, k_system,
                [this](HookCall& c) { return on_job_checked(c, 1); });
    hooks.block(row + pre + "Shift_Picker_K2Node_ComponentBoundEvent_7" + selected, k_system,
                [this](HookCall& c) { return on_shift_picked(c); });
    hooks.block(row + "GamePadSelectionChangedShift", k_system, [this](HookCall& c) { return on_shift_picked(c); });
    hooks.block(row + pre + "AutoPay_CheckBox_K2Node_ComponentBoundEvent_9" + changed, k_system,
                [this](HookCall& c) { return on_autopay(c); });
    hooks.block(row + "OnClickedYes", k_system,
                [this](HookCall& c) { return on_row_button(c, core::ScheduleOp::Fire, 0, "fire"); });
    const char* buttons[] = {"neumorph_button_K2Node_ComponentBoundEvent_8_ButtonClicked",
                             "neumorph_button_1_K2Node_ComponentBoundEvent_11_ButtonClicked",
                             "Button_146_K2Node_ComponentBoundEvent_16_OnButtonClickedEvent"};
    for (std::uint8_t i = 0; i < core::k_pay_buttons; ++i)
    {
        hooks.block(row + pre + buttons[i] + post, k_system,
                    [this, i](HookCall& c) { return on_row_button(c, core::ScheduleOp::Pay, i, "pay"); });
    }
    hooks.block(k_card + std::string("ResumeWork"), k_system, [this](HookCall& c) { return on_resume(c); });
    hooks.block(pc + "BndEvt__PayAllEmployeeSalary_K2Node_ComponentBoundEvent_7_OnButtonClickedEvent" + post, k_system,
                [this](HookCall&) { return on_pay_all(); });
}

void WorkerPlans::routes(SyncRouter& router)
{
    router.on<core::WorkerRosterMsg>(
        [this](SyncContext&, core::PlayerId, const core::WorkerRosterMsg& m) { on_roster(m); });
}

void WorkerPlans::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_client_active = ctx.role == core::Role::Client && ctx.suppressed;
    m_layout_ok = check_plan_layout(k_system) && check_widget_layout(k_system);
    if (m_client_active)
    {
        log_info(k_system, "client: hiring and the schedule go through the host, and the PC tabs list its workers");
    }
}

void WorkerPlans::stop()
{
    m_running = false;
    m_client_active = false;
    m_watch.clear();
    m_book.clear();
    m_asks.clear();
    m_refused.clear();
    m_slot_failed.clear();
    m_have_roster = false;
    m_dirty = false;
    m_added = m_changed = m_asked = m_denied = 0;
}

void WorkerPlans::tick(SyncContext& ctx)
{
    if (!m_running)
    {
        return;
    }
    if (m_client_active)
    {
        send_asks(ctx);
        if (m_have_roster && (m_dirty || !m_apply.waiting(ctx.now)))
        {
            m_dirty = false;
            m_apply.wait(ctx.now);
            apply();
        }
    }
    else if (m_role == core::Role::Host && !m_poll.waiting(ctx.now))
    {
        m_poll.wait(ctx.now);
        send_roster(ctx, false);
    }
}

void WorkerPlans::dump_state(std::vector<std::string>& out, double) const
{
    if (!m_running)
    {
        return;
    }
    out.push_back(std::format("worker plans: {} known, {} added here, {} changed, {} asked, {} denied",
                              m_book.all().size(), m_added, m_changed, m_asked, m_denied));
}

void WorkerPlans::queue(core::ActionId action, core::NetId entity, core::Bytes args, std::string what)
{
    m_asks.push_back(Ask{action, entity, std::move(args), std::move(what)});
}

void WorkerPlans::send_asks(SyncContext& ctx)
{
    for (Ask& ask : std::exchange(m_asks, {}))
    {
        ++m_asked;
        m_actions.request(ctx, ask.action, ask.entity, std::move(ask.args),
                          [this, what = ask.what](const core::ActionOutcome& outcome) { answered(what, outcome); });
    }
}

void WorkerPlans::answered(const std::string& what, const core::ActionOutcome& outcome)
{
    if (outcome.status == core::ActionStatus::Accepted)
    {
        log_info(k_system, std::format("the host accepted: {}", what));
        return;
    }
    ++m_denied;
    log_warn(k_system, std::format("the host refused ({}): {}", static_cast<int>(outcome.status), what));
    m_notices.add(std::format("The host could not do that ({}).", what), core::ToastKind::Warning);
}

bool WorkerPlans::on_hire_click(HookCall& call)
{
    if (!m_client_active)
    {
        return false;
    }
    const std::string pawn_class = hire_card_class(call.get<UObject*>("InputPin").value_or(nullptr));
    if (pawn_class.empty())
    {
        log_warn(k_system, "a hire card's pawn class couldn't be read; nothing was sent");
        return true;
    }
    queue(core::k_action_hire, 0, core::encode_hire(pawn_class), std::format("hire {}", core::short_path(pawn_class)));
    return true;
}

void WorkerPlans::ask_schedule(UObject* object, bool is_pawn, const core::ScheduleCall& call, const char* what)
{
    UObject* pawn = is_pawn ? object : shift_pawn(object);
    const core::NetId id = m_workers.id_of_pawn(pawn);
    if (id == core::k_no_entity)
    {
        log_warn(k_system, std::format("{}: this worker has no host id yet; nothing was sent", what));
        return;
    }
    if (const auto* plan = m_book.find(id); plan && core::is_noop(call, *plan))
    {
        return;
    }
    queue(core::k_action_schedule, id, core::encode_schedule(call), std::format("{} for worker {}", what, id));
}

bool WorkerPlans::on_job_picked(HookCall& call, std::uint8_t slot)
{
    if (!m_client_active)
    {
        return false;
    }
    if (programmatic(call))
    {
        return true;
    }
    const std::string text = text_param(call, "SelectedItem");
    const auto task = row_job_for_text(call.self(), text);
    if (!task)
    {
        log_warn(k_system, std::format("job '{}' isn't one this row knows; nothing was sent", text));
        return true;
    }
    ask_schedule(row_shift(call.self()), false, {core::ScheduleOp::Job, slot, *task}, "job");
    return true;
}

bool WorkerPlans::on_job_checked(HookCall& call, std::uint8_t slot)
{
    if (!m_client_active)
    {
        return false;
    }
    const bool on = call.get<bool>("bIsChecked").value_or(false);
    ask_schedule(row_shift(call.self()), false, {core::ScheduleOp::JobActive, slot, static_cast<std::uint8_t>(on)},
                 "job on or off");
    return true;
}

bool WorkerPlans::on_shift_picked(HookCall& call)
{
    if (!m_client_active)
    {
        return false;
    }
    if (programmatic(call))
    {
        return true;
    }
    const int index = picker_index(row_shift_picker(call.self()));
    if (index < 0 || index > 1)
    {
        log_warn(k_system, std::format("the shift picker answered {}; nothing was sent", index));
        return true;
    }
    ask_schedule(row_shift(call.self()), false, {core::ScheduleOp::Shift, 0, static_cast<std::uint8_t>(index)},
                 "shift");
    return true;
}

bool WorkerPlans::on_autopay(HookCall& call)
{
    if (!m_client_active)
    {
        return false;
    }
    const bool on = call.get<bool>("bIsChecked").value_or(false);
    ask_schedule(row_shift(call.self()), false, {core::ScheduleOp::Autopay, 0, static_cast<std::uint8_t>(on)},
                 "autopay");
    return true;
}

bool WorkerPlans::on_row_button(HookCall& call, core::ScheduleOp op, std::uint8_t value, const char* what)
{
    if (!m_client_active)
    {
        return false;
    }
    ask_schedule(row_shift(call.self()), false, {op, 0, value}, what);
    return true;
}

bool WorkerPlans::on_resume(HookCall& call)
{
    if (!m_client_active)
    {
        return false;
    }
    ask_schedule(owned_card_pawn(call.self()), true, {core::ScheduleOp::Resume, 0, 0}, "resume work");
    return true;
}

bool WorkerPlans::on_pay_all()
{
    if (!m_client_active)
    {
        return false;
    }
    queue(core::k_action_schedule, 0, core::encode_schedule({core::ScheduleOp::PayAll, 0, 0}), "pay all");
    return true;
}

} // namespace gsscoop::game
