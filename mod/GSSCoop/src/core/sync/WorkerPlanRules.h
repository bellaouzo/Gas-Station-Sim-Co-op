#pragma once
// Hiring and the schedule for a joined client (docs/systems/workers.md, "Implemented: hiring and the
// schedule on clients"). The host decides, a client asks.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/WorkerMessages.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gsscoop::core
{

// A client asks the host to hire the worker of this pawn class from the offers; no entity.
inline constexpr ActionId k_action_hire = 140;
// A client changes one setting of a worker's schedule; the entity is the worker.
inline constexpr ActionId k_action_schedule = 141;

enum class ScheduleOp : std::uint8_t
{
    Job,       // slot, value: the EEmployeeTask, or k_job_none to clear the slot
    JobActive, // slot, value 0 or 1
    Shift,     // value: EShiftType
    Autopay,   // value 0 or 1
    Fire,
    Pay,    // value: which of the row's three buttons, 0 to 2
    PayAll, // no entity
    Resume,
};

struct ScheduleCall
{
    ScheduleOp op{ScheduleOp::Job};
    std::uint8_t slot{};
    std::uint8_t value{};

    bool operator==(const ScheduleCall&) const = default;
};

inline constexpr std::uint8_t k_pay_buttons = 3;

// EEmployeeTask values a worker can be given as a job.
bool is_job_task(std::uint8_t task);

Bytes encode_hire(const std::string& pawn_class);
std::optional<std::string> decode_hire(std::span<const std::uint8_t> data);
Bytes encode_schedule(const ScheduleCall& call);
// Nullopt for an op, slot or value out of range.
std::optional<ScheduleCall> decode_schedule(std::span<const std::uint8_t> data);

// A class path from the offers and one from a request name the same class.
bool same_class(const std::string& a, const std::string& b);
bool is_offered(const std::vector<std::string>& offers, const std::string& pawn_class);

// Host: whether the call makes sense for this worker right now. A call that changes nothing is fine.
// The reason is for the log.
struct Verdict
{
    bool ok{true};
    const char* reason{""};
};
Verdict check_schedule(const ScheduleCall& call, const WorkerPlan& plan);

// The call would leave the worker as the plan already has it (a widget that was only redrawn sends these too).
bool is_noop(const ScheduleCall& call, const WorkerPlan& plan);

// The settings of a plan that differ. Wage owed counts once it moves by a whole unit.
struct PlanDiff
{
    bool shift{};
    bool autopay{};
    bool priority{};
    bool owed{};
    std::uint8_t jobs{}; // bit per slot; a slot beyond the shorter list counts as differing
    bool any() const { return shift || autopay || priority || owed || jobs; }
};
PlanDiff diff_plan(const WorkerPlan& have, const WorkerPlan& want);

// Host: tells when the roster has to go out again. The list goes out whole, so what only drifts as the
// workers work (the wage owed growing, which of its jobs a worker is at) waits for k_drift_interval; a
// schedule change, a worker hired or gone and a wage paid go at once.
class RosterWatch
{
  public:
    static constexpr double k_drift_interval = 5.0;

    // The message to send if the roster differs from the one last sent (wage owed within a unit doesn't
    // count), else nullopt.
    std::optional<WorkerRosterMsg> observe(std::vector<WorkerPlan> plans, double now);
    // The next observe() sends even if nothing changed.
    void resend() { m_sent.reset(); }
    void clear() { m_sent.reset(); }

  private:
    std::optional<std::vector<WorkerPlan>> m_sent;
    double m_sent_at{};
};

// Client: the host's plans by worker id.
class PlanBook
{
  public:
    void set(const WorkerRosterMsg& roster);
    const WorkerPlan* find(NetId id) const;
    const std::map<NetId, WorkerPlan>& all() const { return m_plans; }
    void clear() { m_plans.clear(); }

  private:
    std::map<NetId, WorkerPlan> m_plans;
};

} // namespace gsscoop::core
