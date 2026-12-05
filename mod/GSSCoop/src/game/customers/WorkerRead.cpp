#include "WorkerRead.h"

#include "game/engine/ActorRead.h"
#include "game/engine/Prop.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::int32_t k_max_roster = 64;

// TArray<UEmployeeShift*>
const ArrayLayout k_owned{L"OwnedEmployees", sizeof(void*)};
const Prop<UObject*> k_shift_pawn{L"Employee"};

const LayoutTable k_layout{"worker roster",
                           {
                               {L"/Script/GSS2.ShiftsManager", {&k_owned}},
                               {L"/Script/GSS2.EmployeeShift", {&k_shift_pawn}},
                           }};

bool g_layout_ok = false;

} // namespace

std::vector<UObject*> worker_pawns()
{
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(STR("Employee_Base_C"), found);
    std::vector<UObject*> out;
    for (UObject* pawn : found)
    {
        if (live_actor(pawn))
        {
            out.push_back(pawn);
        }
    }
    return out;
}

bool check_worker_layout(std::string_view system)
{
    g_layout_ok = check_layout(system, k_layout);
    return g_layout_ok;
}

std::uint8_t roster_index(UObject* pawn)
{
    UObject* manager = g_layout_ok && pawn ? UObjectGlobals::FindFirstOf(STR("ShiftsManager")) : nullptr;
    const RawArray* owned = manager ? k_owned.array(manager) : nullptr;
    if (!owned || !owned->data || owned->num <= 0 || owned->num > k_max_roster)
    {
        return core::k_no_roster_index;
    }
    for (std::int32_t i = 0; i < owned->num; ++i)
    {
        UObject* shift = *reinterpret_cast<UObject**>(k_owned.entry(*owned, i));
        if (shift && k_shift_pawn.object(shift) == pawn)
        {
            return static_cast<std::uint8_t>(i);
        }
    }
    return core::k_no_roster_index;
}

} // namespace gsscoop::game
