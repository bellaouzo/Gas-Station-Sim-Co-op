#include "MainMenuButtons.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "MenuStyle.h"
#include "MenuWidgets.h"

#include <array>
#include <cstdint>
#include <iterator>
#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_search_interval = 1.0;
constexpr int k_max_attempts = 3;
constexpr float k_code_box_width = 320.0f;
// A mouse click runs the inner button's handler; Enter and gamepad A run OnPressedSelect instead.
constexpr const char* k_click_hooks[] = {
    "/MenuSystemPro/Blueprints/UI/Widgets/MainButton.MainButton_C:"
    "BndEvt__Button_0_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature",
    "/MenuSystemPro/Blueprints/UI/Widgets/MainButton.MainButton_C:OnPressedSelect",
};
constexpr const wchar_t* k_continue_handler =
    STR("BndEvt__ContinueButton_K2Node_ComponentBoundEvent_1_OnClicked__DelegateSignature");
constexpr const wchar_t* k_new_game_handler =
    STR("BndEvt__NewGameButton_K2Node_ComponentBoundEvent_2_OnClicked__DelegateSignature");
// Bound to every map button of the new-game map choice; loads the map after a 1 s loading screen.
constexpr const char* k_map_selected =
    "/MenuSystemPro/Blueprints/UI/Menus/Main/MainMenuOverviewWidgetBP.MainMenuOverviewWidgetBP_C:OnMapSelected";
// What the base game's map button passes.
constexpr const wchar_t* k_base_map_path = STR("/Game/DriveableCar_basic/Maps/DemoMapka");

constexpr const wchar_t* k_labels[] = {
    STR("Host co-op"),
    STR("Join co-op"),
    STR("Host: invite Steam friends"),
    STR("Host: room code"),
    STR("Host: new game"),
    STR("Join a Steam friend"),
    STR("Join with a room code"),
    STR("Join"),
    STR("Back"),
    STR("Cancel"),
};

static_assert(std::size(k_labels) == 10, "one label per MainMenuButtons::Item");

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

UObject* add_to_box(UObject* box, UObject* widget, UObject* spacing_from)
{
    FunctionCall add(box, STR("AddChildToVerticalBox"));
    add.set("Content", widget);
    UObject* slot = add.invoke() ? add.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    // match the spacing of the game's own buttons
    UObject* template_slot = spacing_from ? field_object(spacing_from, STR("Slot")) : nullptr;
    if (template_slot && slot)
    {
        if (const auto* padding = template_slot->GetValuePtrByPropertyNameInChain<std::array<float, 4>>(STR("Padding")))
        {
            FunctionCall pad(slot, STR("SetPadding"));
            pad.set("InPadding", *padding);
            pad.invoke();
        }
    }
    return slot;
}

} // namespace

void MainMenuButtons::install(HookRegistry& hooks)
{
    for (const char* path : k_click_hooks)
    {
        hooks.post(path, "menu", [this](HookCall& call) { on_button_event(call.self()); });
    }
    hooks.pre(k_map_selected, "menu", [this](HookCall&) {
        if (!m_starting_new_game)
        {
            m_map_picked = true;
        }
    });
}

void MainMenuButtons::on_button_event(UObject* button)
{
    for (int i = 0; button && i < ItemCount; ++i)
    {
        if (button == m_items[i].Get())
        {
            m_pressed = static_cast<Item>(i); // handled on the next tick, outside the widget's own event
            return;
        }
    }
}

MainMenuButtons::Choice MainMenuButtons::tick(double now)
{
    UObject* overview = m_overview.Get();
    if (!overview || overview->IsUnreachable())
    {
        if (m_failed || now < m_next_search)
        {
            return {};
        }
        m_next_search = now + k_search_interval;
        overview = find_overview();
        if (!overview || !attach(overview))
        {
            return {};
        }
    }
    if (std::exchange(m_focus_pending, false))
    {
        focus_page(); // the Slate widgets exist one tick after they are shown
    }
    if (const auto item = std::exchange(m_pressed, std::nullopt))
    {
        press(*item);
    }
    apply_status();
    return std::exchange(m_choice, Choice{});
}

void MainMenuButtons::press(Item item)
{
    if (m_page == Page::Busy && item != CancelJoin)
    {
        return;
    }
    switch (item)
    {
    case HostMenu:
        show(Page::Host);
        break;
    case JoinMenu:
        show(Page::Join);
        break;
    case HostInvite:
    case HostCode:
    case HostNewGame:
    case JoinFriend:
        m_choice.click = item == HostInvite    ? Click::HostInvite
                         : item == HostCode    ? Click::HostCode
                         : item == HostNewGame ? Click::HostNewGame
                                               : Click::JoinFriend;
        show(Page::Main);
        break;
    case JoinCode:
        show(Page::Code);
        break;
    case CodeOk:
        if (m_page != Page::Code)
        {
            break; // a second press of the same Join, by Enter and the button at once
        }
        if (std::string code = typed_code(); !code.empty())
        {
            m_choice = Choice{Click::JoinCode, std::move(code)};
            show(Page::Main);
        }
        else
        {
            m_focus_pending = true;
        }
        break;
    case Back:
        show(m_page == Page::Code ? Page::Join : Page::Main);
        break;
    case CancelJoin:
        m_choice.click = Click::Cancel;
        break;
    case ItemCount:
        break;
    }
}

void MainMenuButtons::show(Page page)
{
    m_page = page;
    const auto on = [&](Item item, bool visible) { set_visible(m_items[item].Get(), visible); };
    on(HostMenu, page == Page::Main);
    on(JoinMenu, page == Page::Main);
    on(HostInvite, page == Page::Host);
    on(HostCode, page == Page::Host);
    on(HostNewGame, page == Page::Host);
    on(JoinFriend, page == Page::Join);
    on(JoinCode, page == Page::Join);
    on(CodeOk, page == Page::Code);
    on(Back, page != Page::Main && page != Page::Busy);
    on(CancelJoin, page == Page::Busy && m_status.can_cancel);
    set_visible(m_code_box.Get(), page == Page::Code);
    if (UObject* overview = m_overview.Get())
    {
        FunctionCall nav(overview, STR("RebuildNavigation"));
        nav.set("IsEnabled", true);
        nav.invoke();
    }
    m_focus_pending = true;
}

void MainMenuButtons::focus_page()
{
    switch (m_page)
    {
    case Page::Main:
        set_keyboard_focus(m_items[HostMenu].Get());
        break;
    case Page::Host:
        set_keyboard_focus(m_items[HostInvite].Get());
        break;
    case Page::Join:
        set_keyboard_focus(m_items[JoinFriend].Get());
        break;
    case Page::Code:
        set_keyboard_focus(m_code_box.Get());
        break;
    case Page::Busy:
        set_keyboard_focus(m_items[CancelJoin].Get());
        break;
    }
}

void MainMenuButtons::apply_status()
{
    if (m_status.busy != (m_page == Page::Busy))
    {
        show(m_status.busy ? Page::Busy : Page::Main);
    }
    else if (m_page == Page::Busy && m_status.can_cancel != m_shown.can_cancel)
    {
        set_visible(m_items[CancelJoin].Get(), m_status.can_cancel);
    }
    if (m_status.text != m_shown.text || m_status.kind != m_shown.kind)
    {
        set_status_text(m_status_line, m_status.text, m_status.kind);
    }
    m_shown = m_status;
}

std::string MainMenuButtons::typed_code()
{
    UObject* box = m_code_box.Get();
    return box ? text_box_string(box) : std::string{};
}

void MainMenuButtons::forget()
{
    m_overview = FWeakObjectPtr();
    m_items.fill(FWeakObjectPtr());
    m_code_box = FWeakObjectPtr();
    m_status_line = {};
    m_shown = {};
    m_page = Page::Main;
    m_pressed.reset();
    m_focus_pending = false;
    m_choice = Choice{};
    m_map_picked = false;
    m_failed = false;
    m_attempts = 0;
}

bool MainMenuButtons::attach(UObject* overview)
{
    std::vector<UObject*> added;
    std::array<UObject*, ItemCount> items{};
    for (int i = 0; i < ItemCount; ++i)
    {
        if (i == CodeOk)
        {
            // the text box goes right above its Join button; the menu still works without it
            if (UObject* box = add_code_box(overview))
            {
                added.push_back(box);
                m_code_box = FWeakObjectPtr(box);
            }
        }
        if (i == CancelJoin)
        {
            if (UObject* line = add_status_line(overview))
            {
                added.push_back(line);
            }
        }
        items[i] = add_button(overview, k_labels[i]);
        if (!items[i])
        {
            for (UObject* widget : added)
            {
                remove_from_parent(widget);
            }
            m_code_box = FWeakObjectPtr();
            m_status_line = {};
            if (++m_attempts >= k_max_attempts)
            {
                m_failed = true;
                log_warn("menu", "could not add the co-op buttons to the main menu; use F6 and F8 in game");
            }
            return false;
        }
        added.push_back(items[i]);
    }
    place_after(field_object(overview, STR("MainButtonsVerticalBox")), field_object(overview, STR("LoadGameButton")),
                added);
    m_overview = FWeakObjectPtr(overview);
    for (int i = 0; i < ItemCount; ++i)
    {
        m_items[i] = FWeakObjectPtr(items[i]);
    }
    show(Page::Main);
    m_focus_pending = false; // leave the menu's own focus alone when it first opens
    if (!m_code_box.Get())
    {
        log_warn("menu", "no text box for room codes on the main menu; join by code from the Co-op tab");
    }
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
    if (!add_to_box(box, button, templ))
    {
        log_warn("menu", "could not add a button to MainButtonsVerticalBox");
        remove_from_parent(button);
        return nullptr;
    }
    return button;
}

UObject* MainMenuButtons::add_code_box(UObject* overview)
{
    UObject* tree = field_object(overview, STR("WidgetTree"));
    UObject* box = field_object(overview, STR("MainButtonsVerticalBox"));
    auto* cls = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/UMG.EditableTextBox"));
    if (!tree || !box || !cls)
    {
        return nullptr;
    }
    // Owned by the menu's WidgetTree like its own widgets; the box slot keeps it alive until the menu goes.
    UObject* text_box = UObjectGlobals::NewObject<UObject>(tree, cls);
    if (!text_box)
    {
        return nullptr;
    }
    if (auto* width = text_box->GetValuePtrByPropertyNameInChain<float>(STR("MinimumDesiredWidth")))
    {
        *width = k_code_box_width;
    }
    set_hint(text_box, STR("Room code"));
    UObject* templ = field_object(overview, STR("LoadGameButton"));
    style_code_box(text_box, templ);
    if (!add_to_box(box, text_box, templ))
    {
        return nullptr;
    }
    return text_box;
}

UObject* MainMenuButtons::add_status_line(UObject* overview)
{
    UObject* box = field_object(overview, STR("MainButtonsVerticalBox"));
    UObject* templ = field_object(overview, STR("LoadGameButton"));
    StatusLine line = box ? make_status_line(field_object(overview, STR("WidgetTree")), templ) : StatusLine{};
    UObject* panel = line.panel.Get();
    if (!panel || !add_to_box(box, panel, templ))
    {
        log_warn("menu", "no status line on the main menu; join progress shows in the Co-op tab only");
        return nullptr;
    }
    m_status_line = line;
    return panel;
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

bool MainMenuButtons::open_new_game()
{
    UObject* overview = m_overview.Get();
    if (!overview || overview->IsUnreachable())
    {
        return false;
    }
    FunctionCall run(overview, k_new_game_handler);
    if (!run.valid() || !run.invoke())
    {
        log_warn("menu", "the menu's New Game handler was not found; use the game's New Game button");
        return false;
    }
    return true;
}

bool MainMenuButtons::start_new_game(std::string_view map)
{
    UObject* overview = m_overview.Get();
    if (!overview || overview->IsUnreachable() || map.empty())
    {
        return false;
    }
    const std::wstring path = map == "DemoMapka" ? std::wstring(k_base_map_path) : widen(map);
    FunctionCall run(overview, STR("OnMapSelected"));
    if (!run.set("MapToOpen", FName(path.c_str(), FNAME_Add)))
    {
        log_warn("menu", "the menu's OnMapSelected was not found; can't start a new game");
        return false;
    }
    m_starting_new_game = true;
    const bool ok = run.invoke();
    m_starting_new_game = false;
    return ok;
}

} // namespace gsscoop::game
