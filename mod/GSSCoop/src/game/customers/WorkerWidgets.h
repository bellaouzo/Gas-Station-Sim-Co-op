#pragma once
// The PC employee tabs the game builds: reading what a widget is about, and running one of its handlers on the
// host. Game thread only.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// Checks the widget fields below. False means they read nothing.
bool check_widget_layout(std::string_view system);

// WBP_ScheduleEmployee_C: the UEmployeeShift of the row, and the shift picker.
RC::Unreal::UObject* row_shift(RC::Unreal::UObject* row);
RC::Unreal::UObject* row_shift_picker(RC::Unreal::UObject* row);
// The EEmployeeTask whose name the job pickers show as this text, if the row knows it.
std::optional<std::uint8_t> row_job_for_text(RC::Unreal::UObject* row, std::string_view text);
// The picker's chosen index, or -1.
int picker_index(RC::Unreal::UObject* picker);
// WBP_OwnedEmployee_New_C: the pawn of the card.
RC::Unreal::UObject* owned_card_pawn(RC::Unreal::UObject* card);
// WBP_Employee_C: the pawn class path of a hire card, empty if unreadable.
std::string hire_card_class(RC::Unreal::UObject* card);

// Host: replays the click on the PC's own hire card for this pawn class. False if the PC tab has no such card.
bool click_hire_card(const std::string& pawn_class);
// Host tools: the class of the PC's first hire card, empty if the PC tab has none.
std::string first_hire_card_class();
// Host tools: hires through the PC's first hire card, as clicking it does. A pawn_class other than null is put
// into the card for the click and the card's own class put back after. False if the PC tab has no card.
bool click_first_hire_card(RC::Unreal::UObject* pawn_class);
enum class RowAction : std::uint8_t
{
    Pay0,
    Pay1,
    Pay2,
    Resume,
    PayAll,
};
// Host: runs the handler of the widget the game built for this worker (or for the PC, for PayAll). False if no
// such widget exists, which happens when the host never opened that tab.
bool run_widget_handler(RowAction action, RC::Unreal::UObject* pawn);

} // namespace gsscoop::game
