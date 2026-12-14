#include "WorkerWidgets.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "WorkerRead.h"

#include <cstring>
#include <Unreal/FText.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FS_JobsLocalization: the job's FText, then its EEmployeeTask. An FText keeps the struct 8-aligned.
constexpr std::size_t k_job_text_stride = 0x20;
constexpr std::size_t k_job_enum = 0x18;

const Prop<UObject*> k_row_employee{L"Employee"};
const Prop<UObject*> k_row_shift_picker{L"Shift_Picker"};
const ArrayLayout k_row_jobs{L"TaskNameToEnumx",
                             k_job_text_stride,
                             {{L"JobText_6_E76B59384E8B9463071A8399D49B315D", 0, 0x18},
                              {L"JobEnum_8_DAFDFF22406613604B20A5872DE0151D", k_job_enum, 1}}};
const Prop<UObject*> k_card_pawn{L"Employ"};
const Prop<UObject*> k_card_class{L"AICharacter"};
const ArrayLayout k_pc_cards{L"ArrayEmployee", sizeof(void*)};

const LayoutTable k_layout{"worker tabs",
                           {
                               {L"/Game/Blueprints/Widgets/Schedule/WBP_ScheduleEmployee.WBP_ScheduleEmployee_C",
                                {&k_row_employee, &k_row_shift_picker, &k_row_jobs}},
                               {L"/Game/NewUI/WBP_OwnedEmployee_New.WBP_OwnedEmployee_New_C", {&k_card_pawn}},
                               {L"/Game/Blueprints/Widgets/Computer/WBP_Employee.WBP_Employee_C", {&k_card_class}},
                               {L"/Game/NewUI/PC/PcTabs/PC_Employe.PC_Employe_C", {&k_pc_cards}},
                           }};

constexpr const wchar_t* k_hire_function = L"Clicked Employee";
constexpr const wchar_t* k_pay_all =
    L"BndEvt__PayAllEmployeeSalary_K2Node_ComponentBoundEvent_7_OnButtonClickedEvent__DelegateSignature";
// The same three handlers the client blocks, in the order of ScheduleOp::Pay's value.
constexpr const wchar_t* k_pay_row[] = {
    L"BndEvt__WBP_ScheduleEmployee_neumorph_button_K2Node_ComponentBoundEvent_8_ButtonClicked__DelegateSignature",
    L"BndEvt__WBP_ScheduleEmployee_neumorph_button_1_K2Node_ComponentBoundEvent_11_ButtonClicked__DelegateSignature",
    L"BndEvt__WBP_ScheduleEmployee_Button_146_K2Node_ComponentBoundEvent_16_OnButtonClickedEvent__"
    L"DelegateSignature",
};

std::vector<UObject*> live_widgets(const wchar_t* class_name)
{
    std::vector<UObject*> found;
    find_all_of(class_name, found);
    std::erase_if(found, [](UObject* w) { return !w || w->IsUnreachable() || w->HasAnyFlags(RF_ClassDefaultObject); });
    return found;
}

bool call_on(UObject* widget, const wchar_t* function)
{
    return FunctionCall(widget, function).invoke();
}

} // namespace

bool check_widget_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

UObject* row_shift(UObject* row)
{
    return k_row_employee.object(row);
}

UObject* row_shift_picker(UObject* row)
{
    return k_row_shift_picker.object(row);
}

std::optional<std::uint8_t> row_job_for_text(UObject* row, std::string_view text)
{
    const RawArray* jobs = k_row_jobs.array(row);
    for (std::int32_t i = 0; jobs && jobs->data && i < jobs->num && i < 32; ++i)
    {
        const std::uint8_t* entry = k_row_jobs.entry(*jobs, i);
        if (narrow(reinterpret_cast<const FText*>(entry)->ToString()) == text)
        {
            return entry[k_job_enum];
        }
    }
    return std::nullopt;
}

int picker_index(UObject* picker)
{
    FunctionCall call(picker, STR("GetSelectedIndex"));
    return call.invoke() ? call.get<std::int32_t>("ReturnValue").value_or(-1) : -1;
}

UObject* owned_card_pawn(UObject* card)
{
    return k_card_pawn.object(card);
}

std::string hire_card_class(UObject* card)
{
    UObject* cls = k_card_class.object(card);
    return cls ? narrow(cls->GetPathName()) : std::string{};
}

bool click_hire_card(const std::string& pawn_class)
{
    for (UObject* pc : live_widgets(STR("PC_Employe_C")))
    {
        const RawArray* cards = k_pc_cards.array(pc);
        for (std::int32_t i = 0; cards && cards->data && i < cards->num && i < 32; ++i)
        {
            UObject* card = *reinterpret_cast<UObject**>(k_pc_cards.entry(*cards, i));
            if (!card || hire_card_class(card) != pawn_class)
            {
                continue;
            }
            FunctionCall call(pc, k_hire_function);
            call.set<UObject*>("InputPin", card);
            return call.invoke();
        }
    }
    return false;
}

static UObject* first_hire_card(UObject** pc_out)
{
    for (UObject* pc : live_widgets(STR("PC_Employe_C")))
    {
        const RawArray* cards = k_pc_cards.array(pc);
        for (std::int32_t i = 0; cards && cards->data && i < cards->num && i < 32; ++i)
        {
            if (UObject* card = *reinterpret_cast<UObject**>(k_pc_cards.entry(*cards, i)))
            {
                *pc_out = pc;
                return card;
            }
        }
    }
    return nullptr;
}

std::string first_hire_card_class()
{
    UObject* pc = nullptr;
    return hire_card_class(first_hire_card(&pc));
}

bool click_first_hire_card(UObject* pawn_class)
{
    UObject* pc = nullptr;
    UObject* card = first_hire_card(&pc);
    UObject* own = k_card_class.object(card);
    if (!card || !own || (pawn_class && !k_card_class.set(card, pawn_class)))
    {
        return false;
    }
    FunctionCall call(pc, k_hire_function);
    const bool ok = call.set<UObject*>("InputPin", card) && call.invoke();
    if (pawn_class)
    {
        k_card_class.set(card, own);
    }
    return ok;
}

bool run_widget_handler(RowAction action, UObject* pawn)
{
    if (action == RowAction::PayAll)
    {
        for (UObject* pc : live_widgets(STR("PC_Employe_C")))
        {
            return call_on(pc, k_pay_all);
        }
        return false;
    }
    if (action == RowAction::Resume)
    {
        for (UObject* card : live_widgets(STR("WBP_OwnedEmployee_New_C")))
        {
            if (owned_card_pawn(card) == pawn)
            {
                return call_on(card, STR("ResumeWork"));
            }
        }
        return false;
    }
    const auto button = static_cast<std::size_t>(action) - static_cast<std::size_t>(RowAction::Pay0);
    for (UObject* row : live_widgets(STR("WBP_ScheduleEmployee_C")))
    {
        if (shift_pawn(row_shift(row)) == pawn)
        {
            return call_on(row, k_pay_row[button]);
        }
    }
    return false;
}

} // namespace gsscoop::game
