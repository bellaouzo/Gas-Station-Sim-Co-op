#include "MainMenuButtons.h"

#include "CoopKeys.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"
#include "MenuStyle.h"
#include "MenuWidgets.h"

#include <array>
#include <cstdint>
#include <string>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// A mouse click runs the inner button's handler; Enter and gamepad A run OnPressedSelect instead.
constexpr const char* k_click_hooks[] = {
    "/MenuSystemPro/Blueprints/UI/Widgets/MainButton.MainButton_C:"
    "BndEvt__Button_0_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature",
    "/MenuSystemPro/Blueprints/UI/Widgets/MainButton.MainButton_C:OnPressedSelect",
};
// Bound to every map button of the new-game map choice; loads the map after a 1 s loading screen.
constexpr const char* k_map_selected =
    "/MenuSystemPro/Blueprints/UI/Menus/Main/MainMenuOverviewWidgetBP.MainMenuOverviewWidgetBP_C:OnMapSelected";
// The menu's back action. Escape cancels a rebind, so the menu must not also go back then.
constexpr const char* k_back_hook =
    "/MenuSystemPro/Blueprints/UI/Menus/Main/MainMenuOverviewWidgetBP.MainMenuOverviewWidgetBP_C:OnPressedBack";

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
        if (m_failed || !m_search.due(now))
        {
            return {};
        }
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

} // namespace gsscoop::game
