// WorkerPlans, client side: the host's roster written into this game's ShiftsManager.
#include "core/protocol/WorkerMessages.h"
#include "game/engine/Log.h"
#include "WorkerPlanRead.h"
#include "WorkerPlans.h"
#include "WorkerRead.h"
#include "WorkerShare.h"

#include <algorithm>
#include <format>
#include <unordered_map>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "workers";

std::string describe(const core::WorkerPlan& plan)
{
    std::string jobs;
    for (const auto& job : plan.jobs)
    {
        jobs += std::format("{}{}{}", jobs.empty() ? "" : "/", static_cast<int>(job.task), job.active ? "+" : "-");
    }
    return std::format("shift {}, autopay {}, jobs {}, owed {:.0f}", plan.shift, plan.autopay ? "on" : "off",
                       jobs.empty() ? "none" : jobs, plan.owed);
}

} // namespace

void WorkerPlans::on_roster(const core::WorkerRosterMsg& roster)
{
    if (!m_running || !m_client_active)
    {
        return;
    }
    m_book.set(roster);
    m_have_roster = true;
    m_dirty = true;
}

// A worker this game has no entry for (hired after it joined, or the host's own copy never loaded) is put on
// the roster through the game's own hire call; every setting then comes from the host's plan.
void WorkerPlans::apply()
{
    // Read once: looking each worker's entry up in the game's roster reads the whole roster again.
    std::unordered_map<UObject*, UObject*> shifts;
    for (UObject* shift : owned_shifts())
    {
        if (UObject* pawn = shift_pawn(shift))
        {
            shifts.emplace(pawn, shift);
        }
    }
    for (const auto& [id, plan] : m_book.all())
    {
        UObject* pawn = m_workers.pawn_of(id);
        if (!pawn)
        {
            continue;
        }
        const auto known = shifts.find(pawn);
        UObject* shift = known != shifts.end() ? known->second : nullptr;
        if (!shift)
        {
            if (m_refused.contains(id))
            {
                continue;
            }
            if (!hire_into_roster(pawn) || !(shift = shift_of(pawn)))
            {
                m_refused.insert(id);
                log_warn(k_system, std::format("worker {} couldn't be put on this game's roster; its tab entry is "
                                               "missing",
                                               id));
                continue;
            }
            ++m_added;
            log_info(k_system, std::format("worker {} added to this game's roster", id));
        }
        const core::PlanDiff diff = core::diff_plan(read_plan(shift, pawn), plan);
        if (!diff.any())
        {
            continue;
        }
        const bool ok = write_plan(shift, pawn, plan, diff);
        ++m_changed;
        if (ok)
        {
            m_slot_failed.erase(id);
            log_info(k_system, std::format("worker {}: {}", id, describe(plan)));
        }
        else if (m_slot_failed.insert(id).second)
        {
            log_warn(k_system,
                     std::format("worker {}: {} (a job slot couldn't be made; logged once)", id, describe(plan)));
        }
    }
    for (UObject* shift : owned_shifts())
    {
        if (!shift_pawn(shift) && erase_owned(shift))
        {
            log_info(k_system, "took a roster entry whose pawn is gone off this game's roster");
        }
    }
}

// Before the pawn of a worker the host lost goes away here: the entry has to leave the roster while the game's own
// fire call still has a pawn to work with.
void WorkerPlans::drop_pawn(UObject* pawn)
{
    if (!m_running || !m_client_active || !pawn)
    {
        return;
    }
    drop_from_roster(pawn);
    log_info(k_system, "a fired worker was taken off this game's roster");
}

} // namespace gsscoop::game
