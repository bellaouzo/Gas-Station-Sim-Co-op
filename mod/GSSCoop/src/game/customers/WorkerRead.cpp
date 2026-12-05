#include "WorkerRead.h"

#include "game/engine/ActorRead.h"
#include "game/engine/Prop.h"

#include <cstring>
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

namespace
{

RawArray* owned_array()
{
    UObject* manager = g_layout_ok ? UObjectGlobals::FindFirstOf(STR("ShiftsManager")) : nullptr;
    RawArray* owned = manager ? k_owned.array(manager) : nullptr;
    return owned && owned->data && owned->num > 0 && owned->num <= k_max_roster ? owned : nullptr;
}

} // namespace

std::vector<UObject*> owned_shifts()
{
    std::vector<UObject*> out;
    if (const RawArray* owned = owned_array())
    {
        for (std::int32_t i = 0; i < owned->num; ++i)
        {
            if (UObject* shift = *reinterpret_cast<UObject**>(k_owned.entry(*owned, i)))
            {
                out.push_back(shift);
            }
        }
    }
    return out;
}

UObject* shift_pawn(UObject* shift)
{
    return k_shift_pawn.object(shift);
}

UObject* shift_of(UObject* pawn)
{
    for (UObject* shift : owned_shifts())
    {
        if (shift_pawn(shift) == pawn)
        {
            return shift;
        }
    }
    return nullptr;
}

bool erase_owned(UObject* shift)
{
    RawArray* owned = owned_array();
    for (std::int32_t i = 0; owned && i < owned->num; ++i)
    {
        auto* slot = reinterpret_cast<UObject**>(k_owned.entry(*owned, i));
        if (*slot == shift)
        {
            std::memmove(slot, slot + 1, static_cast<std::size_t>(owned->num - i - 1) * sizeof(UObject*));
            --owned->num;
            return true;
        }
    }
    return false;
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
