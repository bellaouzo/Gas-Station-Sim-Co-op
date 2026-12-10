#pragma once
// Reads and writes a worker's schedule (UEmployeeShift) and the wage owed on its pawn. Game thread only.
#include "core/protocol/WorkerMessages.h"
#include "core/sync/WorkerPlanRules.h"

#include <string_view>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// Checks the fields this file touches. When they don't match the reads answer nothing and the writes do nothing.
bool check_plan_layout(std::string_view system);

// The id is left unset.
core::WorkerPlan read_plan(RC::Unreal::UObject* shift, RC::Unreal::UObject* pawn);
// Writes only what the diff names, straight into the object: the schedule's own setters start jobs on the pawn.
// False if a job slot couldn't be made.
bool write_plan(RC::Unreal::UObject* shift, RC::Unreal::UObject* pawn, const core::WorkerPlan& want,
                const core::PlanDiff& diff);

// Puts a pawn on this game's roster through ShiftsManager:EmployeeHired. False if it didn't end up there.
bool hire_into_roster(RC::Unreal::UObject* pawn);
// Takes a pawn's entry off the roster (ShiftsManager:EmployeeFired while the pawn lives, else the array only).
void drop_from_roster(RC::Unreal::UObject* pawn);

// The offers (Event_NewEmployee_C.CurrentEmployee) as class paths; empty if there is no event.
std::vector<std::string> read_offers();

} // namespace gsscoop::game
