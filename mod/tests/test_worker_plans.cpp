#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/Actions.h"
#include "core/session/MessageRouter.h"
#include "core/sync/WorkerPlanRules.h"

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_cash_job = "/Game/Blueprints/AI/Humans/Employees/Employee_Cash.Employee_Cash_C";
const std::string k_fuel_job = "/Game/Blueprints/AI/Humans/Employees/Employee_Fuel.Employee_Fuel_C";
const std::string k_pawn = "/Game/Blueprints/AICharacters/Employers/Employee_A.Employee_A_C";

WorkerPlan plan(NetId id, std::uint8_t shift = 0)
{
    WorkerPlan p;
    p.id = id;
    p.shift = shift;
    p.autopay = true;
    p.owed = 10.f;
    p.jobs = {WorkerJob{1, true, k_cash_job}, WorkerJob{2, false, k_fuel_job}};
    return p;
}

ScheduleCall call(ScheduleOp op, std::uint8_t slot = 0, std::uint8_t value = 0)
{
    return ScheduleCall{op, slot, value};
}

std::optional<ScheduleCall> round_trip(const ScheduleCall& c)
{
    const Bytes bytes = encode_schedule(c);
    return decode_schedule(bytes);
}

} // namespace

TEST(worker_plans_roster_round_trips_to_clients)
{
    WorkerRosterMsg roster{{plan(7), plan(8, 1)}};
    const auto back = decode(encode(Message{roster}));
    CHECK(back.has_value());
    const auto* got = std::get_if<WorkerRosterMsg>(&*back);
    CHECK(got != nullptr);
    CHECK(*got == roster);
    CHECK(direction_of(Message{roster}) == Direction::ToClient);
    CHECK(static_cast<int>(type_of(Message{roster})) == 220);
}

TEST(worker_plans_roster_rejects_bad_values)
{
    CHECK(plan(7).valid());
    WorkerPlan bad = plan(0);
    CHECK(!bad.valid());
    bad = plan(7, 2);
    CHECK(!bad.valid());
    bad = plan(7);
    bad.priority = 2;
    CHECK(!bad.valid());
    bad = plan(7);
    bad.owed = std::numeric_limits<float>::quiet_NaN();
    CHECK(!bad.valid());
    bad.owed = -1.f;
    CHECK(!bad.valid());
    bad = plan(7);
    bad.jobs.push_back(WorkerJob{});
    CHECK(!bad.valid());
    bad = plan(7);
    bad.jobs[0].path = std::string(k_max_job_path + 1, 'x');
    CHECK(!bad.jobs[0].valid());
    CHECK(!decode(encode(Message{WorkerRosterMsg{{bad}}})).has_value());
    WorkerRosterMsg many;
    for (std::size_t i = 0; i <= k_max_roster_workers; ++i)
    {
        many.workers.push_back(plan(static_cast<NetId>(i + 1)));
    }
    CHECK(!many.valid());
}

TEST(worker_plans_a_bad_entry_fails_the_whole_message)
{
    WorkerRosterMsg roster{{plan(7), plan(8)}};
    roster.workers[1].shift = 5;
    CHECK(!decode(encode(Message{roster})).has_value());
}

TEST(worker_plans_hire_args_round_trip)
{
    const auto back = decode_hire(encode_hire(k_pawn));
    CHECK(back.has_value());
    CHECK_EQ(*back, k_pawn);
    CHECK(!decode_hire(encode_hire("")).has_value());
    Bytes padded = encode_hire(k_pawn);
    padded.push_back(0);
    CHECK(!decode_hire(padded).has_value());
    CHECK(!decode_hire(Bytes{}).has_value());
}

TEST(worker_plans_schedule_args_round_trip)
{
    for (const ScheduleCall c :
         {call(ScheduleOp::Job, 1, 9), call(ScheduleOp::Job, 0, k_job_none), call(ScheduleOp::JobActive, 1, 1),
          call(ScheduleOp::Shift, 0, 1), call(ScheduleOp::Autopay, 0, 0), call(ScheduleOp::Fire),
          call(ScheduleOp::Pay, 0, 2), call(ScheduleOp::PayAll), call(ScheduleOp::Resume)})
    {
        const auto back = round_trip(c);
        CHECK(back.has_value());
        CHECK(*back == c);
    }
}

TEST(worker_plans_schedule_args_reject_out_of_range)
{
    CHECK(!round_trip(call(ScheduleOp::Job, 2, 1)).has_value());
    CHECK(!round_trip(call(ScheduleOp::Job, 0, 5)).has_value()); // not a job task
    CHECK(!round_trip(call(ScheduleOp::JobActive, 0, 2)).has_value());
    CHECK(!round_trip(call(ScheduleOp::Shift, 0, 2)).has_value());
    CHECK(!round_trip(call(ScheduleOp::Autopay, 0, 7)).has_value());
    CHECK(!round_trip(call(ScheduleOp::Pay, 0, 3)).has_value());
    CHECK(!decode_schedule(Bytes{static_cast<std::uint8_t>(99), 0, 0}).has_value());
    CHECK(!decode_schedule(Bytes{0, 0}).has_value());
    CHECK(!decode_schedule(Bytes{0, 0, 1, 0}).has_value());
}

TEST(worker_plans_offers_match_by_class_path)
{
    const std::vector<std::string> offers{k_pawn, "/Game/Blueprints/AICharacters/Employers/Employee_B.Employee_B_C"};
    CHECK(is_offered(offers, k_pawn));
    CHECK(is_offered(offers, "/game/blueprints/aicharacters/employers/employee_a.employee_a_c"));
    CHECK(!is_offered(offers, "/Game/Blueprints/AICharacters/Employers/Employee_C.Employee_C_C"));
    CHECK(!is_offered(offers, ""));
    CHECK(!is_offered({}, k_pawn));
}

TEST(worker_plans_schedule_checks_against_the_workers_slots)
{
    const WorkerPlan p = plan(7);
    CHECK(check_schedule(call(ScheduleOp::Job, 0, 4), p).ok);
    CHECK(check_schedule(call(ScheduleOp::Job, 0, 1), p).ok);  // unchanged
    CHECK(!check_schedule(call(ScheduleOp::Job, 0, 2), p).ok); // the other slot has it
    CHECK(!check_schedule(call(ScheduleOp::Job, 1, 1), p).ok);
    CHECK(check_schedule(call(ScheduleOp::Job, 1, k_job_none), p).ok);
    WorkerPlan one = p;
    one.jobs.pop_back();
    CHECK(check_schedule(call(ScheduleOp::Job, 1, 4), one).ok); // fills the next slot
    one.jobs.clear();
    CHECK(!check_schedule(call(ScheduleOp::Job, 1, 4), one).ok); // can't skip the first
    CHECK(!check_schedule(call(ScheduleOp::JobActive, 0, 1), one).ok);
    CHECK(check_schedule(call(ScheduleOp::JobActive, 1, 1), p).ok);
    one.owed = 0.f;
    CHECK(check_schedule(call(ScheduleOp::Fire), one).ok);
    CHECK(!check_schedule(call(ScheduleOp::Fire), p).ok); // still owed wages
}

TEST(worker_plans_noop_calls_are_spotted)
{
    const WorkerPlan p = plan(7);
    CHECK(is_noop(call(ScheduleOp::Job, 0, 1), p));
    CHECK(!is_noop(call(ScheduleOp::Job, 0, 3), p));
    CHECK(is_noop(call(ScheduleOp::JobActive, 0, 1), p));
    CHECK(!is_noop(call(ScheduleOp::JobActive, 1, 1), p));
    CHECK(is_noop(call(ScheduleOp::Shift, 0, 0), p));
    CHECK(!is_noop(call(ScheduleOp::Shift, 0, 1), p));
    CHECK(is_noop(call(ScheduleOp::Autopay, 0, 1), p));
    CHECK(!is_noop(call(ScheduleOp::Fire), p));
    CHECK(!is_noop(call(ScheduleOp::Pay, 0, 0), p));
    WorkerPlan none = p;
    none.jobs.clear();
    CHECK(is_noop(call(ScheduleOp::Job, 0, k_job_none), none));
}

TEST(worker_plans_diff_names_what_changed)
{
    const WorkerPlan a = plan(7);
    CHECK(!diff_plan(a, a).any());
    WorkerPlan b = a;
    b.owed = 10.5f; // under a unit
    CHECK(!diff_plan(a, b).any());
    b.owed = 12.f;
    CHECK(diff_plan(a, b).owed);
    b = a;
    b.shift = 1;
    b.autopay = false;
    b.priority = 1;
    const PlanDiff d = diff_plan(a, b);
    CHECK(d.shift && d.autopay && d.priority && !d.owed && d.jobs == 0);
    b = a;
    b.jobs[1].active = true;
    CHECK_EQ(diff_plan(a, b).jobs, std::uint8_t{2});
    b.jobs.pop_back();
    CHECK_EQ(diff_plan(a, b).jobs, std::uint8_t{2}); // the slot the host no longer has
    WorkerPlan shorter = a;
    shorter.jobs.clear();
    CHECK_EQ(diff_plan(shorter, a).jobs, std::uint8_t{3});
}

TEST(worker_plans_watch_sends_only_changes)
{
    RosterWatch watch;
    const auto first = watch.observe({plan(7), plan(8)}, 0.0);
    CHECK(first.has_value());
    CHECK_EQ(first->workers.size(), std::size_t{2});
    CHECK(!watch.observe({plan(7), plan(8)}, 100.0).has_value());
    WorkerPlan drift = plan(8);
    drift.owed = 10.4f; // wages tick up a little at a time
    CHECK(!watch.observe({plan(7), drift}, 100.0).has_value());
    CHECK(watch.observe({plan(7), plan(8, 1)}, 100.0).has_value());
    CHECK(!watch.observe({plan(7), plan(8, 1)}, 100.0).has_value());
    CHECK(watch.observe({plan(7)}, 100.0).has_value());          // a worker left
    CHECK(watch.observe({plan(7), plan(9)}, 100.0).has_value()); // another came
    watch.resend();
    CHECK(watch.observe({plan(7), plan(9)}, 100.0).has_value());
    CHECK(!watch.observe({plan(7), plan(9)}, 100.0).has_value());
}

TEST(worker_plans_watch_holds_back_what_only_drifts)
{
    RosterWatch watch;
    CHECK(watch.observe({plan(7), plan(8)}, 10.0).has_value());
    WorkerPlan earning = plan(8);
    earning.owed += 3.f; // a minute's wage
    CHECK(!watch.observe({plan(7), earning}, 11.0).has_value());
    WorkerPlan other_job = plan(7);
    other_job.priority = 1;
    CHECK(!watch.observe({other_job, earning}, 10.0 + RosterWatch::k_drift_interval - 0.5).has_value());
    const auto sent = watch.observe({other_job, earning}, 10.0 + RosterWatch::k_drift_interval);
    CHECK(sent.has_value());
    CHECK_EQ(sent->workers[1].owed, earning.owed);
    CHECK(!watch.observe({other_job, earning}, 100.0).has_value());
    // What a player did goes at once, drift or not.
    WorkerPlan paid = earning;
    paid.owed = 0.f;
    CHECK(watch.observe({other_job, paid}, 100.5).has_value());
    WorkerPlan autopay = paid;
    autopay.autopay = !autopay.autopay;
    CHECK(watch.observe({other_job, autopay}, 100.6).has_value());
    WorkerPlan no_jobs = other_job;
    no_jobs.jobs.clear();
    CHECK(watch.observe({no_jobs, autopay}, 100.7).has_value());
    CHECK(watch.observe({no_jobs, autopay, plan(9)}, 100.8).has_value());
}

TEST(worker_plans_book_keeps_the_latest_roster)
{
    PlanBook book;
    book.set(WorkerRosterMsg{{plan(7), plan(8)}});
    CHECK(book.find(7) != nullptr);
    CHECK(book.find(8) != nullptr);
    book.set(WorkerRosterMsg{{plan(8, 1)}});
    CHECK(book.find(7) == nullptr);
    CHECK_EQ(book.find(8)->shift, std::uint8_t{1});
    book.clear();
    CHECK(book.all().empty());
}

TEST(worker_plans_actions_answer_bad_args)
{
    ActionHost host;
    host.on(k_action_hire, [](PlayerId, NetId, std::span<const std::uint8_t> args) {
        return decode_hire(args) ? ActionReply{ActionStatus::Accepted, {}, std::nullopt}
                                 : ActionReply{ActionStatus::BadArgs, {}, std::nullopt};
    });
    host.on(k_action_schedule, [](PlayerId, NetId, std::span<const std::uint8_t> args) {
        return decode_schedule(args) ? ActionReply{ActionStatus::Accepted, {}, std::nullopt}
                                     : ActionReply{ActionStatus::BadArgs, {}, std::nullopt};
    });
    ActionRequestMsg hire{1, k_action_hire, k_no_entity, encode_hire(k_pawn)};
    CHECK(host.handle(2, hire).result.status == ActionStatus::Accepted);
    hire.args = {5}; // a name 5 bytes long, with none after it
    CHECK(host.handle(2, hire).result.status == ActionStatus::BadArgs);
    ActionRequestMsg sched{2, k_action_schedule, 7, encode_schedule(call(ScheduleOp::Shift, 0, 1))};
    CHECK(host.handle(2, sched).result.status == ActionStatus::Accepted);
    sched.args = encode_schedule(call(ScheduleOp::Shift, 0, 1));
    sched.args[2] = 9;
    CHECK(host.handle(2, sched).result.status == ActionStatus::BadArgs);
    CHECK(k_action_hire == 140 && k_action_schedule == 141);
}
