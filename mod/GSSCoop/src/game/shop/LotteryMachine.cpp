#include "LotteryMachine.h"

#include "game/engine/CachedObject.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <format>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using core::LotteryButton;

constexpr const char* k_screen_class = "/Game/Blueprints/Widgets/Lottery_WBP.Lottery_WBP_C:";

struct ButtonInfo
{
    const wchar_t* field;
    const char* handler;
};

// Indexed by LotteryButton.
constexpr ButtonInfo k_buttons[] = {
    {L"LeftButton",
     "BndEvt__Lottery_WBP_LeftButton_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature"},
    {L"RightButton",
     "BndEvt__Lottery_WBP_RightButton_K2Node_ComponentBoundEvent_1_OnButtonClickedEvent__DelegateSignature"},
    {L"StartButton",
     "BndEvt__Lottery_WBP_StartButton_K2Node_ComponentBoundEvent_2_OnButtonClickedEvent__DelegateSignature"},
    {L"CancelButton",
     "BndEvt__Lottery_WBP_CancelButton_K2Node_ComponentBoundEvent_3_OnButtonClickedEvent__DelegateSignature"},
    {L"YesButton",
     "BndEvt__Lottery_WBP_YesButton_K2Node_ComponentBoundEvent_4_OnButtonClickedEvent__DelegateSignature"},
    {L"NoButton", "BndEvt__Lottery_WBP_NoButton_K2Node_ComponentBoundEvent_5_OnButtonClickedEvent__DelegateSignature"},
    {L"EndButton",
     "BndEvt__Lottery_WBP_EndButton_K2Node_ComponentBoundEvent_6_OnButtonClickedEvent__DelegateSignature"},
};
static_assert(std::size(k_buttons) == core::k_lottery_buttons);

// ALotteryMachine (GSS2.hpp)
const Prop<std::uint8_t> k_state{L"LotteryState"};
const Prop<std::int32_t> k_preset{L"LotteryPreset"};
const Prop<float> k_earnings{L"CurrentEarnings"};
const Prop<std::int32_t> k_seconds{L"CurrentTimeInSeconds"};
const Prop<std::int32_t> k_name_index{L"CurrentNameIndex"};
const Prop<float> k_multiplier{L"HappyAngryMultiplier"};
const Prop<FName> k_map{L"MachineMapName"};
// Lottery_WBP_C and UWidgetSwitcher
const Prop<std::int32_t> k_choice{L"CurrentParametersIndex"};
const Prop<std::int32_t> k_page{L"ActiveWidgetIndex"};

UObject* user_widget(UObject* component)
{
    FunctionCall get(component, STR("GetUserWidgetObject"));
    return get.invoke() ? get.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::wstring wide(const char* s)
{
    return std::wstring(s, s + std::char_traits<char>::length(s));
}

void call_loaded(UObject* obj, const wchar_t* function)
{
    FunctionCall call(obj, function);
    call.set<bool>("GameLoaded", true);
    call.invoke();
}

template <class T> void write_if_differs(const Prop<T>& prop, UObject* obj, T value)
{
    if (prop.get(obj) != value)
    {
        prop.set(obj, value);
    }
}

} // namespace

UObject* lottery_machine()
{
    return first_live_of(STR("LotteryMachine"));
}

UObject* lottery_screen(UObject* machine)
{
    if (UObject* widget = field_object(machine, STR("Widget")))
    {
        return widget;
    }
    return user_widget(field_object(machine, STR("LotteryWidget")));
}

UObject* lottery_prize(UObject* machine)
{
    return user_widget(field_object(machine, STR("PrizeWidget")));
}

std::string lottery_handler_path(LotteryButton button)
{
    return std::string(k_screen_class) + k_buttons[static_cast<std::size_t>(button)].handler;
}

bool lottery_button_enabled(UObject* screen, LotteryButton button)
{
    FunctionCall get(field_object(screen, k_buttons[static_cast<std::size_t>(button)].field), STR("GetIsEnabled"));
    return get.invoke() && get.get<bool>("ReturnValue").value_or(false);
}

bool press_lottery_button(UObject* screen, LotteryButton button)
{
    const std::wstring name = wide(k_buttons[static_cast<std::size_t>(button)].handler);
    FunctionCall press(screen, name.c_str());
    return press.invoke();
}

std::optional<core::LotteryScreenMsg> read_lottery(UObject* machine)
{
    const auto state = k_state.get(machine);
    const auto preset = k_preset.get(machine);
    const auto earnings = k_earnings.get(machine);
    const auto seconds = k_seconds.get(machine);
    if (!state || !preset || !earnings || !seconds)
    {
        return std::nullopt;
    }
    core::LotteryScreenMsg msg{*state,
                               *preset,
                               *earnings,
                               *seconds,
                               k_name_index.get(machine).value_or(0),
                               k_multiplier.get(machine).value_or(0.f)};
    UObject* screen = lottery_screen(machine);
    msg.page = k_page.get(field_object(screen, STR("WidgetSwitcher_0"))).value_or(0);
    msg.choice = k_choice.get(screen).value_or(0);
    return msg;
}

void write_lottery(UObject* machine, const core::LotteryScreenMsg& msg)
{
    write_if_differs(k_state, machine, msg.state);
    write_if_differs(k_preset, machine, msg.preset);
    write_if_differs(k_earnings, machine, msg.earnings);
    write_if_differs(k_seconds, machine, msg.seconds);
    write_if_differs(k_name_index, machine, msg.name_index);
    write_if_differs(k_multiplier, machine, msg.multiplier);
    write_if_differs(k_choice, lottery_screen(machine), msg.choice);
}

void redraw_lottery(UObject* machine, const core::LotteryScreenMsg& msg, const core::LotteryRedraw& what)
{
    UObject* screen = lottery_screen(machine);
    if (what.state)
    {
        // The load path: it puts the screen on the page for the round's state and shows the saved winner,
        // without paying or rolling anything.
        call_loaded(screen, STR("UpdateMachineStateAfterLoad"));
        call_loaded(lottery_prize(machine), STR("UpdatePrizeStateAfterLoad"));
        FunctionCall(machine, msg.state == core::k_lottery_running ? STR("LightOn") : STR("LightOff")).invoke();
    }
    if (msg.state == 0 && (what.choice || what.state))
    {
        FunctionCall change(screen, STR("ChangeLotteryParameters"));
        change.set<std::int32_t>("Index", msg.choice);
        change.invoke();
    }
    if (what.page || what.state)
    {
        FunctionCall page(field_object(screen, STR("WidgetSwitcher_0")), STR("SetActiveWidgetIndex"));
        page.set<std::int32_t>("Index", msg.page);
        page.invoke();
    }
    if (what.time || what.state)
    {
        FunctionCall(screen, STR("UpdateTime")).invoke();
    }
    if (what.earnings || what.state)
    {
        FunctionCall(screen, STR("UpdateEarnings")).invoke();
        FunctionCall(screen, STR("UpdateSummaryValue")).invoke();
    }
}

std::string lottery_map(UObject* machine)
{
    const FName* map = k_map.ptr(machine);
    return map ? narrow(map->ToString()) : std::string();
}

bool set_lottery_seconds(UObject* machine, int seconds)
{
    return k_seconds.set(machine, seconds);
}

std::string lottery_text(const core::LotteryScreenMsg& msg)
{
    static constexpr const char* k_states[] = {"ready", "running", "finished"};
    return std::format("{}, preset {}, {}s left, earnings {:.2f}, page {}, choice {}",
                       msg.state < 3 ? k_states[msg.state] : "?", msg.preset, msg.seconds, msg.earnings, msg.page,
                       msg.choice);
}

} // namespace gsscoop::game
