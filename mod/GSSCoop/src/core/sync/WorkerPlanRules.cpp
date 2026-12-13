#include "WorkerPlanRules.h"

#include "core/Bytes.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

// EEmployeeTask: CLEANING 0, CASH_REGISTER 1, FUEL 2, GARAGE 3, ICE_CREAM_VENDING 4, RESTOCK 9
constexpr std::uint8_t k_job_tasks[] = {0, 1, 2, 3, 4, 9};
constexpr float k_owed_step = 1.f;

char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

enum class RosterChange
{
    None,
    Drift,
    Now,
};

RosterChange plan_change(const WorkerPlan& sent, const WorkerPlan& now)
{
    const PlanDiff d = diff_plan(sent, now);
    if (sent.id != now.id || d.shift || d.autopay || d.jobs || sent.jobs != now.jobs ||
        (d.owed && now.owed < sent.owed))
    {
        return RosterChange::Now;
    }
    return d.owed || d.priority ? RosterChange::Drift : RosterChange::None;
}

RosterChange roster_change(const std::vector<WorkerPlan>& sent, const std::vector<WorkerPlan>& now)
{
    if (sent.size() != now.size())
    {
        return RosterChange::Now;
    }
    RosterChange change = RosterChange::None;
    for (std::size_t i = 0; i < now.size(); ++i)
    {
        change = std::max(change, plan_change(sent[i], now[i]));
    }
    return change;
}

} // namespace

bool is_job_task(std::uint8_t task)
{
    return std::find(std::begin(k_job_tasks), std::end(k_job_tasks), task) != std::end(k_job_tasks);
}

Bytes encode_hire(const std::string& pawn_class)
{
    ByteWriter w;
    w.str(pawn_class);
    return w.take();
}

std::optional<std::string> decode_hire(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    std::string path = r.str();
    if (!r.ok() || !r.at_end() || path.empty())
    {
        return std::nullopt;
    }
    return path;
}

Bytes encode_schedule(const ScheduleCall& call)
{
    ByteWriter w;
    w.u8(static_cast<std::uint8_t>(call.op));
    w.u8(call.slot);
    w.u8(call.value);
    return w.take();
}

std::optional<ScheduleCall> decode_schedule(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const std::uint8_t op = r.u8();
    ScheduleCall call;
    call.slot = r.u8();
    call.value = r.u8();
    if (!r.ok() || !r.at_end() || op > static_cast<std::uint8_t>(ScheduleOp::Resume))
    {
        return std::nullopt;
    }
    call.op = static_cast<ScheduleOp>(op);
    switch (call.op)
    {
    case ScheduleOp::Job:
        if (call.slot >= k_max_worker_jobs || (call.value != k_job_none && !is_job_task(call.value)))
        {
            return std::nullopt;
        }
        break;
    case ScheduleOp::JobActive:
        if (call.slot >= k_max_worker_jobs || call.value > 1)
        {
            return std::nullopt;
        }
        break;
    case ScheduleOp::Shift:
    case ScheduleOp::Autopay:
        if (call.value > 1)
        {
            return std::nullopt;
        }
        break;
    case ScheduleOp::Pay:
        if (call.value >= k_pay_buttons)
        {
            return std::nullopt;
        }
        break;
    default:
        break;
    }
    return call;
}

bool same_class(const std::string& a, const std::string& b)
{
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return lower(x) == lower(y); });
}

bool is_offered(const std::vector<std::string>& offers, const std::string& pawn_class)
{
    return !pawn_class.empty() &&
           std::any_of(offers.begin(), offers.end(), [&](const std::string& o) { return same_class(o, pawn_class); });
}

Verdict check_schedule(const ScheduleCall& call, const WorkerPlan& plan)
{
    const auto slot = static_cast<std::size_t>(call.slot);
    switch (call.op)
    {
    case ScheduleOp::Job:
        if (slot > plan.jobs.size())
        {
            return {false, "the first slot is empty"};
        }
        if (call.value != k_job_none && slot < k_max_worker_jobs)
        {
            const std::size_t other = 1 - slot;
            if (other < plan.jobs.size() && plan.jobs[other].task == call.value)
            {
                return {false, "the other slot has that job"};
            }
        }
        return {};
    case ScheduleOp::JobActive:
        return slot < plan.jobs.size() ? Verdict{} : Verdict{false, "no job in that slot"};
    case ScheduleOp::Fire:
        // The game won't fire a worker it still owes; it shows a message and asks you to pay first.
        return plan.owed > 0.f ? Verdict{false, "still owed wages, pay first"} : Verdict{};
    default:
        return {};
    }
}

bool is_noop(const ScheduleCall& call, const WorkerPlan& plan)
{
    const auto slot = static_cast<std::size_t>(call.slot);
    switch (call.op)
    {
    case ScheduleOp::Job:
        return call.value == k_job_none ? slot >= plan.jobs.size()
                                        : slot < plan.jobs.size() && plan.jobs[slot].task == call.value;
    case ScheduleOp::JobActive:
        return slot < plan.jobs.size() && plan.jobs[slot].active == (call.value != 0);
    case ScheduleOp::Shift:
        return plan.shift == call.value;
    case ScheduleOp::Autopay:
        return plan.autopay == (call.value != 0);
    default:
        return false;
    }
}

PlanDiff diff_plan(const WorkerPlan& have, const WorkerPlan& want)
{
    PlanDiff d;
    d.shift = have.shift != want.shift;
    d.autopay = have.autopay != want.autopay;
    d.priority = have.priority != want.priority;
    d.owed = std::abs(have.owed - want.owed) >= k_owed_step;
    const std::size_t slots = std::max(have.jobs.size(), want.jobs.size());
    for (std::size_t i = 0; i < slots && i < 8; ++i)
    {
        const bool both = i < have.jobs.size() && i < want.jobs.size();
        if (!both || !(have.jobs[i] == want.jobs[i]))
        {
            d.jobs = static_cast<std::uint8_t>(d.jobs | (1u << i));
        }
    }
    return d;
}

std::optional<WorkerRosterMsg> RosterWatch::observe(std::vector<WorkerPlan> plans, double now)
{
    if (m_sent)
    {
        const RosterChange change = roster_change(*m_sent, plans);
        if (change == RosterChange::None || (change == RosterChange::Drift && now - m_sent_at < k_drift_interval))
        {
            return std::nullopt;
        }
    }
    m_sent = plans;
    m_sent_at = now;
    return WorkerRosterMsg{std::move(plans)};
}

void PlanBook::set(const WorkerRosterMsg& roster)
{
    m_plans.clear();
    for (const auto& plan : roster.workers)
    {
        m_plans[plan.id] = plan;
    }
}

const WorkerPlan* PlanBook::find(NetId id) const
{
    const auto it = m_plans.find(id);
    return it == m_plans.end() ? nullptr : &it->second;
}

} // namespace gsscoop::core
