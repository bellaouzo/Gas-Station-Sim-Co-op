// MainMenuButtons' widgets: the buttons, the room code box, the status line and the panel behind them.
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "MainMenuButtons.h"
#include "MenuStyle.h"
#include "MenuWidgets.h"

#include <array>
#include <iterator>
#include <string>
#include <Unreal/UObject.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr int k_max_attempts = 3;
constexpr float k_code_box_width = 320.0f;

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

} // namespace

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

} // namespace gsscoop::game
