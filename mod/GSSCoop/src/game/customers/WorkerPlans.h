#pragma once
// Hiring and the schedule on a joined client (docs/systems/workers.md, "Implemented: hiring and the schedule on
// clients"). The client's PC tabs ask the host; the host runs the game's own hire and schedule calls and sends the
// roster, which the client writes into its own ShiftsManager so its tabs list every host worker. Game thread only.
#include "core/Every.h"
#include "core/protocol/ActionMessages.h"
#include "core/protocol/WorkerMessages.h"
#include "core/session/Actions.h"
#include "core/sync/WorkerPlanRules.h"
#include "game/SyncSystem.h"

#include <set>
#include <span>
#include <string>
#include <vector>

namespace gsscoop::game
{

class HookCall;
class Notices;
class PlayerActions;
class WorkerShare;

class WorkerPlans final : public SyncSystem
{
  public:
    WorkerPlans(PlayerActions& actions, WorkerShare& workers, Notices& notices);

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void dump_state(std::vector<std::string>& out, double now) const override;

  private:
    struct Ask
    {
        core::ActionId action{};
        core::NetId entity{core::k_no_entity};
        core::Bytes args;
        std::string what;
    };

    // client hooks: each returns true to skip the game's own handling
    void hook_widgets(HookRegistry& hooks);
    bool on_hire_click(HookCall& call);
    bool on_job_picked(HookCall& call, std::uint8_t slot);
    bool on_job_checked(HookCall& call, std::uint8_t slot);
    bool on_shift_picked(HookCall& call);
    bool on_autopay(HookCall& call);
    bool on_row_button(HookCall& call, core::ScheduleOp op, std::uint8_t value, const char* what);
    bool on_resume(HookCall& call);
    bool on_pay_all();
    void ask_schedule(RC::Unreal::UObject* shift_or_pawn, bool is_pawn, const core::ScheduleCall& call,
                      const char* what);
    void queue(core::ActionId action, core::NetId entity, core::Bytes args, std::string what);
    void send_asks(SyncContext& ctx);
    void answered(const std::string& what, const core::ActionOutcome& outcome);

    // client: the host's roster into this game's
    void on_roster(const core::WorkerRosterMsg& roster);
    void apply();
    void drop_pawn(RC::Unreal::UObject* pawn);

    // host: the actions, and the roster going out
    core::ActionReply on_hire(const std::string& pawn_class);
    core::ActionReply on_schedule(core::NetId worker, std::span<const std::uint8_t> args);
    core::ActionReply run_schedule(const core::ScheduleCall& call, RC::Unreal::UObject* pawn,
                                   RC::Unreal::UObject* shift);
    std::vector<core::WorkerPlan> read_roster() const;
    void send_roster(SyncContext& ctx, bool force);

    PlayerActions& m_actions;
    WorkerShare& m_workers;
    Notices& m_notices;
    core::RosterWatch m_watch;
    core::PlanBook m_book;
    std::vector<Ask> m_asks;
    std::set<core::NetId> m_refused;     // client: workers EmployeeHired didn't take
    std::set<core::NetId> m_slot_failed; // client: workers whose job slot failure was logged
    core::Every m_poll{0.5};
    core::Every m_apply{1.0};
    bool m_client_active{};
    bool m_have_roster{};
    bool m_dirty{};
    bool m_layout_ok{};
    int m_added{};
    int m_changed{};
    int m_asked{};
    int m_denied{};
};

} // namespace gsscoop::game
