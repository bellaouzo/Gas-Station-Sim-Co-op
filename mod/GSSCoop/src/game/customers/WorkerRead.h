#pragma once
// Reads on the worker pawns (Employee_Base_C) and the roster they are hired into. Game thread only.
#include "core/protocol/WorkerMessages.h"

#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// Every live worker pawn, replicas included.
std::vector<RC::Unreal::UObject*> worker_pawns();

// Checks the roster's layout (ShiftsManager.OwnedEmployees, EmployeeShift.Employee). When it doesn't match,
// roster_index() answers k_no_roster_index and pairing leans on class, name and place.
bool check_worker_layout(std::string_view system);

// The pawn's place in ShiftsManager.OwnedEmployees, or k_no_roster_index if it isn't hired or can't be read.
std::uint8_t roster_index(RC::Unreal::UObject* pawn);

// The UEmployeeShift entries of ShiftsManager.OwnedEmployees, in order, without null ones.
std::vector<RC::Unreal::UObject*> owned_shifts();
// The pawn of one entry, null if it is gone.
RC::Unreal::UObject* shift_pawn(RC::Unreal::UObject* shift);
// The entry of a pawn, null if it isn't in the roster.
RC::Unreal::UObject* shift_of(RC::Unreal::UObject* pawn);
// Takes an entry out of OwnedEmployees without running any game code. False if it wasn't there.
bool erase_owned(RC::Unreal::UObject* shift);

} // namespace gsscoop::game
