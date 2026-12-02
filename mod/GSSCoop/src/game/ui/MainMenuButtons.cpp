#include "MainMenuButtons.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FText's bytes as a function returns them. We never destroy the parameter block that held them, so
// handing them to the widget moves that one reference rather than sharing it.
using RawText = std::array<std::uint8_t, 0x18>;

constexpr double k_search_interval = 1.0;
constexpr int k_max_attempts = 3;
// A mouse click runs the inner button's handler; Enter and gamepad A run OnPressedSelect instead.
constexpr const char* k_click_hooks[] = {
    "/MenuSystemPro/Blueprints/UI/Widgets/MainButton.MainButton_C:"
    "BndEvt__Button_0_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature",
    "/MenuSystemPro/Blueprints/UI/Widgets/MainButton.MainButton_C:OnPressedSelect",
};
constexpr const wchar_t* k_continue_handler =
    STR("BndEvt__ContinueButton_K2Node_ComponentBoundEvent_1_OnClicked__DelegateSignature");

// The menu blueprint's own WidgetTree also holds a MainMenuOverviewWidgetBP, a template with no buttons.
// Only the live menu has its button fields filled in.
UObject* find_overview()
{
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(STR("MainMenuOverviewWidgetBP_C"), found);
    for (UObject* obj : found)
    {
        if (obj && !obj->IsUnreachable() && !obj->HasAnyFlags(RF_ClassDefaultObject) &&
            !obj->HasAnyFlags(RF_ArchetypeObject) && field_object(obj, STR("LoadGameButton")) &&
            field_object(obj, STR("MainButtonsVerticalBox")))
        {
            return obj;
        }
    }
    return nullptr;
}

void remove_from_parent(UObject* widget)
{
    FunctionCall remove(widget, STR("RemoveFromParent"));
    remove.invoke();
}

// A VerticalBoxSlot's layout. The slot object itself dies when its widget is removed.
struct SlotLayout
{
    std::array<std::uint8_t, 8> size{};  // FSlateChildSize
    std::array<float, 4> padding{};  // FMargin
    std::uint8_t h_align{};
    std::uint8_t v_align{};
};

template <class T> void read_field(UObject* obj, const wchar_t* name, T& out)
{
    if (const T* p = obj->GetValuePtrByPropertyNameInChain<T>(name))
    {
        out = *p;
    }
}

template <class T> void call_setter(UObject* slot, const wchar_t* fn, std::string_view param, T value)
{
    FunctionCall set(slot, fn);
    set.set(param, value);
    set.invoke();
}

std::optional<SlotLayout> read_layout(UObject* widget)
{
    UObject* slot = field_object(widget, STR("Slot"));
    if (!slot)
    {
        return std::nullopt;
    }
    SlotLayout layout;
    read_field(slot, STR("Size"), layout.size);
    read_field(slot, STR("Padding"), layout.padding);
    read_field(slot, STR("HorizontalAlignment"), layout.h_align);
    read_field(slot, STR("VerticalAlignment"), layout.v_align);
    return layout;
}

void apply_layout(UObject* slot, const SlotLayout& layout)
{
    call_setter(slot, STR("SetSize"), "InSize", layout.size);
    call_setter(slot, STR("SetPadding"), "InPadding", layout.padding);
    call_setter(slot, STR("SetHorizontalAlignment"), "InHorizontalAlignment", layout.h_align);
    call_setter(slot, STR("SetVerticalAlignment"), "InVerticalAlignment", layout.v_align);
}

std::vector<UObject*> children_after(UObject* box, UObject* anchor)
{
    FunctionCall index(box, STR("GetChildIndex"));
    index.set("Content", anchor);
    FunctionCall count(box, STR("GetChildrenCount"));
    std::vector<UObject*> out;
    if (!index.invoke() || !count.invoke())
    {
        return out;
    }
    const int first = index.get<int>("ReturnValue").value_or(-1) + 1;
    const int total = count.get<int>("ReturnValue").value_or(0);
    for (int i = first; first > 0 && i < total; ++i)
    {
        FunctionCall at(box, STR("GetChildAt"));
        at.set("Index", i);
        if (UObject* child = at.invoke() ? at.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr)
        {
            out.push_back(child);
        }
    }
    return out;
}

// UMG has no InsertChildAt for scripts, and new buttons land at the end, so everything else after `anchor`
// is taken out and put back after them in the same order and with the same layout.
void place_after(UObject* box, UObject* anchor, UObject* first, UObject* second)
{
    if (!box || !anchor)
    {
        return;
    }
    for (UObject* child : children_after(box, anchor))
    {
        const auto layout = child == first || child == second ? std::nullopt : read_layout(child);
        if (!layout)
        {
            continue;
        }
        FunctionCall remove(box, STR("RemoveChild"));
        remove.set("Content", child);
        FunctionCall add(box, STR("AddChildToVerticalBox"));
        add.set("Content", child);
        if (remove.invoke() && add.invoke())
        {
            if (UObject* slot = add.get<UObject*>("ReturnValue").value_or(nullptr))
            {
                apply_layout(slot, *layout);
            }
        }
    }
}

std::optional<RawText> make_text(const wchar_t* text)
{
    auto* lib = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr,
                                                           STR("/Script/Engine.Default__KismetTextLibrary"));
    FunctionCall conv(lib, STR("Conv_StringToText"));
    if (!conv.set_string("InString", text) || !conv.invoke())
    {
        return std::nullopt;
    }
    return conv.get<RawText>("ReturnValue");
}

void set_label(UObject* button, const wchar_t* label)
{
    const auto text = make_text(label);
    if (!text)
    {
        return;
    }
    // PreConstruct copies Text into the inner TextBlock whenever the button is added to a panel.
    if (auto* field = button->GetValuePtrByPropertyNameInChain<RawText>(STR("Text")))
    {
        *field = *text;
    }
    if (UObject* block = field_object(button, STR("ButtonText")))
    {
        FunctionCall set(block, STR("SetText"));
        set.set("InText", *text);
        set.invoke();
    }
}

} // namespace

void MainMenuButtons::install(HookRegistry& hooks)
{
    for (const char* path : k_click_hooks)
    {
        hooks.post(path, "menu", [this](HookCall& call) { on_button_event(call.self()); });
    }
}

void MainMenuButtons::on_button_event(UObject* button)
{
    if (!button)
    {
        return;
    }
    if (button == m_host.Get())
    {
        m_click = Click::Host;
    }
    else if (button == m_join.Get())
    {
        m_click = Click::Join;
    }
}

MainMenuButtons::Click MainMenuButtons::tick(double now)
{
    UObject* overview = m_overview.Get();
    if (!overview || overview->IsUnreachable())
    {
        if (m_failed || now < m_next_search)
        {
            return Click::None;
        }
        m_next_search = now + k_search_interval;
        overview = find_overview();
        if (!overview || !attach(overview))
        {
            return Click::None;
        }
    }
    return std::exchange(m_click, Click::None);
}

void MainMenuButtons::forget()
{
    m_overview = FWeakObjectPtr();
    m_host = FWeakObjectPtr();
    m_join = FWeakObjectPtr();
    m_click = Click::None;
    m_failed = false;
    m_attempts = 0;
}

bool MainMenuButtons::attach(UObject* overview)
{
    UObject* host = add_button(overview, STR("Host co-op"));
    UObject* join = host ? add_button(overview, STR("Join co-op")) : nullptr;
    if (!join)
    {
        if (host)
        {
            remove_from_parent(host);
        }
        if (++m_attempts >= k_max_attempts)
        {
            m_failed = true;
            log_warn("menu", "could not add the co-op buttons to the main menu; use F6 and F8 in game");
        }
        return false;
    }
    place_after(field_object(overview, STR("MainButtonsVerticalBox")), field_object(overview, STR("LoadGameButton")),
                host, join);
    FunctionCall nav(overview, STR("RebuildNavigation"));
    nav.set("IsEnabled", true);
    nav.invoke();
    m_overview = FWeakObjectPtr(overview);
    m_host = FWeakObjectPtr(host);
    m_join = FWeakObjectPtr(join);
    log_info("menu", "added Host co-op and Join co-op to the main menu");
    return true;
}

UObject* MainMenuButtons::add_button(UObject* overview, const wchar_t* label)
{
    UObject* templ = field_object(overview, STR("LoadGameButton"));
    UObject* box = field_object(overview, STR("MainButtonsVerticalBox"));
    auto* wbl = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr,
                                                           STR("/Script/UMG.Default__WidgetBlueprintLibrary"));
    if (!templ || !box || !wbl)
    {
        log_warn("menu", "main menu has no LoadGameButton or button box yet");
        return nullptr;
    }
    FunctionCall owner(overview, STR("GetOwningPlayer"));
    owner.invoke();

    FunctionCall create(wbl, STR("Create"));
    create.set("WorldContextObject", overview);
    create.set("WidgetType", static_cast<UObject*>(templ->GetClassPrivate()));
    create.set("OwningPlayer", owner.get<UObject*>("ReturnValue").value_or(nullptr));
    UObject* button = create.invoke() ? create.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    if (!button)
    {
        log_warn("menu", "WidgetBlueprintLibrary.Create gave no MainButton");
        return nullptr;
    }
    set_label(button, label);
    FunctionCall add(box, STR("AddChildToVerticalBox"));
    add.set("Content", button);
    if (!add.invoke() || !add.get<UObject*>("ReturnValue").value_or(nullptr))
    {
        log_warn("menu", "could not add a button to MainButtonsVerticalBox");
        remove_from_parent(button);
        return nullptr;
    }
    // match the spacing of the game's own buttons
    UObject* template_slot = field_object(templ, STR("Slot"));
    UObject* slot = add.get<UObject*>("ReturnValue").value_or(nullptr);
    if (template_slot && slot)
    {
        if (const auto* padding = template_slot->GetValuePtrByPropertyNameInChain<std::array<float, 4>>(STR("Padding")))
        {
            FunctionCall pad(slot, STR("SetPadding"));
            pad.set("InPadding", *padding);
            pad.invoke();
        }
    }
    return button;
}

bool MainMenuButtons::continue_latest_save()
{
    UObject* overview = m_overview.Get();
    if (!overview || overview->IsUnreachable())
    {
        return false;
    }
    // The menu fills in the Continue target about 2 s after it opens (UpdateContinueButton), and only then
    // enables the button. Running the handler before that does nothing.
    UObject* button = field_object(overview, STR("ContinueButton"));
    const auto* enabled = button ? button->GetValuePtrByPropertyNameInChain<bool>(STR("bIsWidgetEnabled")) : nullptr;
    if (!enabled || !*enabled)
    {
        return false;
    }
    FunctionCall run(overview, k_continue_handler);
    if (!run.valid())
    {
        if (!std::exchange(m_continue_missing_logged, true))
        {
            log_warn("menu", "the menu's Continue handler was not found; load your save by hand");
        }
        return false;
    }
    return run.invoke();
}

} // namespace gsscoop::game
