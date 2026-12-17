#include "WorkerTools.h"

#include "core/sync/WorkerPlanRules.h"
#include "game/customers/ManagerCall.h"
#include "game/customers/WorkerPlanRead.h"
#include "game/customers/WorkerRead.h"
#include "game/customers/WorkerWidgets.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/PropertyText.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// EEmployeeTask, in the order new workers get them: the three jobs of the client copies trace.
struct Job
{
    std::uint8_t task;
    const char* name;
};
constexpr Job k_jobs[] = {{9, "restocking"}, {0, "cleaning"}, {1, "the register"}};

constexpr float k_owed = 50.f;
const Prop<std::uint8_t> k_current_shift{L"CurrentShift"}; // UShiftsManager, EShiftType: DAY 0, NIGHT 1
constexpr const wchar_t* k_employers = L"/Game/Blueprints/AICharacters/Employers/";

const char* shift_name(std::uint8_t shift)
{
    return shift == 0 ? "day" : "night";
}

// Caravan:GetOwnerCharacters on a parameter block the engine builds and frees, so the returned array doesn't leak.
std::optional<std::int32_t> owner_count(UObject* caravan)
{
    UFunction* function = caravan->GetFunctionByNameInChain(STR("GetOwnerCharacters"));
    if (!function)
    {
        return std::nullopt;
    }
    ParmsBlock parms(function);
    caravan->ProcessEvent(function, parms.data());
    for (FProperty* p : function_params(function))
    {
        if (narrow(p->GetName()) == "ReturnValue" && p->GetSize() == sizeof(RawArray))
        {
            return p->ContainerPtrToValuePtr<RawArray>(parms.data())->num;
        }
    }
    return std::nullopt;
}

// PC_Employe_C:Clicked Employee takes a caravan with nobody in it.
int free_beds()
{
    std::vector<UObject*> caravans;
    find_all_of(STR("Caravan_Base_C"), caravans);
    int free = 0;
    for (UObject* caravan : caravans)
    {
        free += live_actor(caravan) && owner_count(caravan) == 0;
    }
    return free;
}

std::vector<std::string> hired_classes()
{
    std::vector<std::string> out;
    for (UObject* shift : owned_shifts())
    {
        if (UObject* pawn = shift_pawn(shift))
        {
            out.push_back(class_path(pawn));
        }
    }
    return out;
}

// The game never offers a class that is already hired. Same model family as the card (new or old NPC models).
std::string unhired_class(const std::string& card, const std::vector<std::string>& hired)
{
    std::vector<std::wstring> names;
    if (card.find("_NBM_") != std::string::npos)
    {
        for (int i = 1; i <= 15; ++i)
        {
            names.push_back(std::format(L"Employee_Base_NBM_FE_{:02}", i));
            names.push_back(std::format(L"Employee_Base_NBM_Ma_{:02}", i));
        }
    }
    for (int i = 1; i <= 18; ++i)
    {
        names.push_back(std::format(L"Employee_Base_{}", i));
    }
    for (const auto& name : names)
    {
        const std::string path = narrow(std::wstring(k_employers) + name + L"." + name + L"_C");
        if (std::find(hired.begin(), hired.end(), path) == hired.end())
        {
            return path;
        }
    }
    return {};
}

UObject* new_entry(const std::vector<UObject*>& before)
{
    for (UObject* shift : owned_shifts())
    {
        if (std::find(before.begin(), before.end(), shift) == before.end())
        {
            return shift;
        }
    }
    return nullptr;
}

} // namespace

void WorkerTools::rows(const ToolContext&, std::vector<core::ToolRow>& out)
{
    using core::ToolCategory;
    const auto shifts = owned_shifts();
    auto row = tool_row("worker:hire", ToolCategory::Customers, "WK", "Hire a worker on this shift",
                        "Through the PC hire card, so open the PC Employees tab once first. Needs a free caravan "
                        "bed. Jobs go restocking, cleaning, register in turn",
                        "Hire");
    row.have = std::format("{} hired, {} free beds", shifts.size(), free_beds());
    out.push_back(std::move(row));
    std::size_t owing = 0;
    for (UObject* shift : shifts)
    {
        const auto plan = read_plan(shift, shift_pawn(shift));
        owing += !plan.autopay && plan.owed >= 1.f;
    }
    row =
        tool_row("worker:unpaid", ToolCategory::Customers, "WK", "Owe wages to every worker (autopay off)",
                 "Autopay off and 50 owed per worker, for the pay and fire tests: firing is refused until paid", "Set");
    row.have = std::format("{} of {} owed", owing, shifts.size());
    out.push_back(std::move(row));
}

ToolResult WorkerTools::hire(const ToolContext&)
{
    if (free_beds() == 0)
    {
        return failed("no free caravan bed; buy one with Unlocks, Buy another caravan (worker bed)");
    }
    const std::string card = first_hire_card_class();
    if (card.empty())
    {
        return failed("no hire card: open the PC on the Employees tab once (Unlock employees first)");
    }
    const auto hired = hired_classes();
    UObject* swap = nullptr;
    std::string pawn_class = card;
    if (std::find(hired.begin(), hired.end(), card) != hired.end())
    {
        pawn_class = unhired_class(card, hired);
        swap = pawn_class.empty() ? nullptr : find_or_load_object(pawn_class);
        if (!swap)
        {
            return failed("the card's worker is already hired and no other worker class could be loaded");
        }
    }
    const auto before = owned_shifts();
    if (!click_first_hire_card(swap))
    {
        return failed("PC_Employe_C:Clicked Employee couldn't be called");
    }
    UObject* shift = new_entry(before);
    if (!shift)
    {
        return failed("the game hired nobody (Clicked Employee ran, but the roster didn't grow)");
    }
    std::string text = std::format("Hired {}{}", core::pretty_name(short_class_name(pawn_class)),
                                   swap ? " (the card's own worker was already hired)" : "");
    text += set_up(shift, before.size());
    return done(text + std::format("; {} free beds left. Clients get the worker through the roster sync", free_beds()));
}

std::string WorkerTools::set_up(UObject* shift, std::size_t hired)
{
    const Job& job = k_jobs[hired % std::size(k_jobs)];
    const bool job_ok = ManagerCall(STR("AssignNewEmployeeTask_byTaskEnum"))
                            .with<UObject*>("EmployeeShift", shift)
                            .with<std::int32_t>("Priority", 0)
                            .with<std::uint8_t>("TaskToAssign", job.task)
                            .with<bool>("bActive", true)
                            .run();
    std::string text = job_ok ? std::format(", on {}", job.name) : std::string(", job not set");
    const auto current = k_current_shift.get(find_first_of(STR("ShiftsManager")));
    UObject* pawn = shift_pawn(shift);
    if (!current)
    {
        return text + ", the current shift isn't readable";
    }
    if (read_plan(shift, pawn).shift != *current)
    {
        ManagerCall(STR("SetEmployeeAssignedShift"))
            .with<UObject*>("EmployeeShift", shift)
            .with<std::uint8_t>("NewShift", *current)
            .run();
        if (read_plan(shift, pawn).shift != *current)
        {
            core::WorkerPlan want = read_plan(shift, pawn);
            want.shift = *current;
            core::PlanDiff diff;
            diff.shift = true;
            write_plan(shift, pawn, want, diff);
            text += " (shift written, the game refused the change)";
        }
        FunctionCall(shift, STR("ShiftStarted")).invoke();
    }
    return text + std::format(", {} shift (the current one)", shift_name(read_plan(shift, pawn).shift));
}

ToolResult WorkerTools::owe_wages()
{
    const auto shifts = owned_shifts();
    if (shifts.empty())
    {
        return failed("no hired workers");
    }
    int set = 0;
    for (UObject* shift : shifts)
    {
        UObject* pawn = shift_pawn(shift);
        ManagerCall(STR("SetEmployeeAutopay"))
            .with<UObject*>("Employee", shift)
            .with<bool>("bNewAutopayValue", false)
            .run();
        core::WorkerPlan want = read_plan(shift, pawn);
        core::PlanDiff diff;
        diff.owed = want.owed < k_owed;
        want.owed = std::max(want.owed, k_owed);
        write_plan(shift, pawn, want, diff);
        const auto now = read_plan(shift, pawn);
        set += !now.autopay && now.owed >= k_owed;
    }
    return done(std::format("{} of {} workers now have autopay off and at least {:.0f} owed; the fire button refuses "
                            "until they are paid. Clients see it through the roster sync",
                            set, shifts.size(), k_owed));
}

std::optional<ToolResult> WorkerTools::run(const ToolContext& ctx, std::string_view id, core::GiveAmount)
{
    if (id == "worker:hire")
    {
        return hire(ctx);
    }
    if (id == "worker:unpaid")
    {
        return owe_wages();
    }
    return std::nullopt;
}

} // namespace gsscoop::game
