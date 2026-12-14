#include "MainMenuButtons.h"

#include "CoopKeys.h"
#include "core/ScopedSet.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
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
// The menu's back action. Escape cancels a rebind, so the menu must not also go back then.
constexpr const char* k_back_hook =
    "/MenuSystemPro/Blueprints/UI/Menus/Main/MainMenuOverviewWidgetBP.MainMenuOverviewWidgetBP_C:OnPressedBack";
// What the base game's map button passes.
constexpr const wchar_t* k_base_map_path = STR("/Game/DriveableCar_basic/Maps/DemoMapka");

constexpr const wchar_t* k_labels[] = {
    STR("Host co-op"),
    STR("Join co-op"),
    STR("Co-op keys"),
    STR("Co-op look"),
    STR("Join a Steam friend"),
    STR("Join with a room code"),
    STR("Join"),
    STR("Back"),
    STR("Cancel"),
    STR("Update GSSCoop"),
};

static_assert(std::size(k_labels) == 10, "one label per MainMenuButtons::Item");

// The menu blueprint's own WidgetTree also holds a MainMenuOverviewWidgetBP, a template with no buttons.
// Only the live menu has its button fields filled in.
UObject* find_overview()
{
    std::vector<UObject*> found;
    find_all_of(STR("MainMenuOverviewWidgetBP_C"), found);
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
    hooks.block(k_back_hook, "menu", [this](HookCall&) { return m_keys.capturing().has_value(); });
    m_version.install(hooks);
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
    if (!m_worlds.on_button_event(button) && !m_keys_menu.on_button_event(button))
    {
        m_look_menu.on_button_event(button);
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
    if (m_page == Page::Worlds)
    {
        take_worlds_choice();
    }
    if (m_page == Page::Keys && m_keys_menu.tick(now))
    {
        show(Page::Main);
    }
    if (m_page == Page::Look && m_look_menu.tick())
    {
        show(Page::Main);
    }
    apply_status();
    return std::exchange(m_choice, Choice{});
}

void MainMenuButtons::take_worlds_choice()
{
    using Action = WorldsMenu::Action;
    const auto choice = m_worlds.tick();
    switch (choice.action)
    {
    case Action::None:
        break;
    case Action::Host:
    case Action::HostCode:
        m_choice = Choice{choice.action == Action::Host ? Click::HostWorld : Click::HostWorldCode, {}, choice.id, {}};
        break;
    case Action::NewGame:
        m_choice.click = Click::NewWorld;
        break;
    case Action::WantSaves:
        m_choice.click = Click::WantSaves;
        break;
    case Action::Import:
        m_choice = Choice{Click::ImportSave, {}, {}, choice.id};
        break;
    case Action::Rename:
        m_choice = Choice{Click::RenameWorld, {}, choice.id, choice.text};
        break;
    case Action::Delete:
        m_choice = Choice{Click::DeleteWorld, {}, choice.id, {}};
        break;
    case Action::Close:
        show(Page::Main);
        break;
    }
}

void MainMenuButtons::show_worlds(std::vector<core::MenuRow> worlds, const std::string& select, const std::string& note)
{
    if (m_page == Page::Busy || !m_overview.Get())
    {
        return;
    }
    if (m_page != Page::Worlds)
    {
        show(Page::Worlds);
    }
    m_worlds.open(std::move(worlds), select, note);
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
        m_choice.click = m_worlds_built ? Click::OpenWorlds : Click::HostLatest;
        break;
    case JoinMenu:
        show(Page::Join);
        break;
    case OpenKeys:
        show(Page::Keys);
        m_keys_menu.open();
        break;
    case OpenLook:
        show(Page::Look);
        m_look_menu.open();
        break;
    case JoinFriend:
        m_choice.click = Click::JoinFriend;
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
    case UpdateMod:
        m_choice.click = Click::Update;
        break;
    case ItemCount:
        break;
    }
}

void MainMenuButtons::show(Page page)
{
    m_page = page;
    const bool co_op_page =
        page == Page::Worlds || page == Page::Keys || page == Page::Look || page == Page::Join || page == Page::Code;
    const auto on = [&](Item item, bool visible) { set_visible(m_items[item].Get(), visible); };
    on(HostMenu, page == Page::Main);
    on(JoinMenu, page == Page::Main);
    on(OpenKeys, page == Page::Main && m_keys_built);
    on(OpenLook, page == Page::Main && m_look_built);
    on(JoinFriend, page == Page::Join);
    on(JoinCode, page == Page::Join);
    on(CodeOk, page == Page::Code);
    on(Back, page == Page::Join || page == Page::Code);
    on(CancelJoin, page == Page::Busy && m_status.can_cancel);
    on(UpdateMod, page == Page::Main && !m_update_label.empty());
    set_visible(m_code_box.Get(), page == Page::Code);
    show_text(m_join_title.Get(), page == Page::Join   ? "Join co-op"
                                  : page == Page::Code ? "Join with a room code"
                                                       : "");
    if (page != Page::Worlds && m_worlds.is_open())
    {
        m_worlds.close();
    }
    if (page != Page::Keys && m_keys_menu.is_open())
    {
        m_keys_menu.close();
    }
    if (page != Page::Look && m_look_menu.is_open())
    {
        m_look_menu.close();
    }
    hide_game_buttons(co_op_page);
    show_panel(co_op_page);
    rebuild_navigation();
    m_focus_pending = true;
}

void MainMenuButtons::rebuild_navigation()
{
    if (UObject* overview = m_overview.Get())
    {
        FunctionCall nav(overview, STR("RebuildNavigation"));
        nav.set("IsEnabled", true);
        nav.invoke();
    }
}

void MainMenuButtons::set_update(std::string label)
{
    if (label == m_update_label)
    {
        return;
    }
    m_update_label = std::move(label);
    UObject* button = m_items[UpdateMod].Get();
    if (!button)
    {
        return; // attach() picks the label up
    }
    if (!m_update_label.empty())
    {
        set_label(button, widen(m_update_label).c_str());
    }
    set_visible(button, m_page == Page::Main && !m_update_label.empty());
    rebuild_navigation();
}

void MainMenuButtons::focus_page()
{
    switch (m_page)
    {
    case Page::Main:
        set_keyboard_focus(m_items[HostMenu].Get());
        break;
    case Page::Worlds:
    case Page::Keys:
    case Page::Look:
        break; // WorldsMenu, KeysMenu and LookMenu focus their own pages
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

void MainMenuButtons::hide_game_buttons(bool hide)
{
    if (!hide)
    {
        unhide(m_hidden);
        m_hidden.clear();
        return;
    }
    UObject* overview = m_overview.Get();
    if (!m_hidden.empty() || !overview)
    {
        return;
    }
    std::vector<UObject*> ours;
    for (const auto& widget : m_ours)
    {
        ours.push_back(widget.Get());
    }
    m_hidden = hide_others(field_object(overview, STR("MainButtonsVerticalBox")), ours);
}

void MainMenuButtons::show_panel(bool shown)
{
    UObject* overview = m_overview.Get();
    if (shown && overview && !std::exchange(m_backdrop_tried, true))
    {
        // Wrapping takes the column out of Slate and back, which drops the keyboard focus; every page sets
        // the focus again on the next tick.
        m_backdrop = make_backdrop(field_object(overview, STR("WidgetTree")),
                                   field_object(overview, STR("MainButtonsVerticalBox")));
        if (!m_backdrop.panel.Get())
        {
            log_warn("menu", "could not put a panel behind the co-op screens; their text only has a shadow");
        }
    }
    show_backdrop(m_backdrop, shown);
}

void MainMenuButtons::forget()
{
    m_overview = FWeakObjectPtr();
    m_items.fill(FWeakObjectPtr());
    m_code_box = FWeakObjectPtr();
    m_join_title = FWeakObjectPtr();
    m_backdrop = {};
    m_backdrop_tried = false;
    m_worlds.forget();
    m_worlds_built = false;
    m_keys_menu.forget();
    m_keys_built = false;
    m_look_menu.forget();
    m_look_built = false;
    m_ours.clear();
    m_hidden.clear();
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
    m_version.attach_main_menu(overview);
    std::vector<UObject*> added;
    std::array<UObject*, ItemCount> items{};
    const auto give_up = [&] {
        for (UObject* widget : added)
        {
            remove_from_parent(widget);
        }
        m_code_box = m_join_title = FWeakObjectPtr();
        m_status_line = {};
        if (++m_attempts >= k_max_attempts)
        {
            m_failed = true;
            log_warn("menu", "could not add the co-op buttons to the main menu; use F6 and F8 in game");
        }
        return false;
    };
    UObject* box = field_object(overview, STR("MainButtonsVerticalBox"));
    UObject* templ = field_object(overview, STR("LoadGameButton"));
    for (int i = 0; i < ItemCount; ++i)
    {
        if (i == JoinFriend)
        {
            if (UObject* title = add_menu_text(field_object(overview, STR("WidgetTree")), box, templ, MenuText::Title))
            {
                added.push_back(title);
                m_join_title = FWeakObjectPtr(title);
            }
        }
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
        items[i] = make_menu_button(overview, k_labels[i]);
        if (!items[i])
        {
            return give_up();
        }
        added.push_back(items[i]);
    }
    m_worlds_built = m_worlds.build(overview, added);
    if (!m_worlds_built)
    {
        log_warn("menu", "Host co-op hosts your latest save instead of opening the co-op worlds screen");
    }
    m_keys_built = m_keys_menu.build(overview, added);
    m_look_built = m_look_menu.build(overview, added);
    place_after(box, templ, added);
    m_overview = FWeakObjectPtr(overview);
    for (UObject* widget : added)
    {
        m_ours.emplace_back(widget);
    }
    for (int i = 0; i < ItemCount; ++i)
    {
        m_items[i] = FWeakObjectPtr(items[i]);
    }
    if (!m_update_label.empty())
    {
        set_label(items[UpdateMod], widen(m_update_label).c_str());
    }
    show(Page::Main);
    m_focus_pending = false; // leave the menu's own focus alone when it first opens
    if (!m_code_box.Get())
    {
        log_warn("menu", "no text box for room codes on the main menu; join by code from the Co-op tab");
    }
    log_info("menu", std::string("added Host co-op, Join co-op") + (m_keys_built ? ", Co-op keys" : "") +
                         (m_look_built ? ", Co-op look" : "") + " to the main menu");
    log_info("menu", "co-op screens: " + describe_menu_style(templ));
    return true;
}

UObject* MainMenuButtons::add_code_box(UObject* overview)
{
    UObject* box = field_object(overview, STR("MainButtonsVerticalBox"));
    UObject* templ = field_object(overview, STR("LoadGameButton"));
    UObject* text_box =
        box ? make_text_box(field_object(overview, STR("WidgetTree")), templ, STR("Room code"), k_code_box_width)
            : nullptr;
    return text_box && add_to_menu_box(box, text_box, templ) ? text_box : nullptr;
}

UObject* MainMenuButtons::add_status_line(UObject* overview)
{
    UObject* box = field_object(overview, STR("MainButtonsVerticalBox"));
    UObject* templ = field_object(overview, STR("LoadGameButton"));
    StatusLine line = box ? make_status_line(field_object(overview, STR("WidgetTree")), templ) : StatusLine{};
    UObject* panel = line.panel.Get();
    if (!panel || !add_to_menu_box(box, panel, templ))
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
    core::ScopedSet starting(m_starting_new_game, true);
    return run.invoke();
}

} // namespace gsscoop::game
