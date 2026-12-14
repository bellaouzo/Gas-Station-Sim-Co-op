#include "LookMenu.h"

#include "common/Ini.h"
#include "common/Platform.h"
#include "core/sync/PlayerStyles.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "MenuStyle.h"
#include "MenuWidgets.h"
#include "platform/Config.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_note = "How the other players see you. Changes are saved and show at once; in game, the "
                               "Co-op tab (Ctrl+O) changes them too.";
constexpr const char* k_colour_help =
    "On your name tag, in the player list and on your character's top. Auto gets one nobody else has.";
constexpr const char* k_character_help = "The body the other players see you as. Auto picks one for you.";

} // namespace

bool LookMenu::build(UObject* overview, std::vector<UObject*>& added)
{
    UObject* tree = field_object(overview, STR("WidgetTree"));
    UObject* box = field_object(overview, STR("MainButtonsVerticalBox"));
    UObject* templ = field_object(overview, STR("LoadGameButton"));
    const std::size_t first_added = added.size();
    const auto fail = [&](const char* what) {
        for (std::size_t i = first_added; i < added.size(); ++i)
        {
            remove_from_parent(added[i]);
        }
        added.resize(first_added);
        forget();
        log_warn("menu", std::format("could not build the co-op look screen ({}); set Colour and Character in "
                                     "GSSCoop.ini or the Co-op tab",
                                     what));
        return false;
    };
    const auto add_text = [&](MenuText kind) -> UObject* {
        UObject* text = add_menu_text(tree, box, templ, kind);
        if (text)
        {
            added.push_back(text);
        }
        return text;
    };
    if (!tree || !box || !templ)
    {
        return fail("the menu has no button box");
    }
    UObject* title = add_text(MenuText::Title);
    UObject* note = add_text(MenuText::Note);
    if (!title || !note)
    {
        return fail("text");
    }
    m_title = FWeakObjectPtr(title);
    m_note = FWeakObjectPtr(note);
    for (int i = 0; i < RowCount; ++i)
    {
        UObject* button = make_menu_button(overview, i == Back ? STR("Back") : STR(""));
        if (!button)
        {
            return fail("a row");
        }
        set_visible(button, false);
        added.push_back(button);
        m_rows[i] = FWeakObjectPtr(button);
        if (i != Back)
        {
            UObject* detail = add_text(MenuText::Detail);
            if (!detail)
            {
                return fail("a row");
            }
            m_details[i] = FWeakObjectPtr(detail);
        }
    }
    m_overview = FWeakObjectPtr(overview);
    return true;
}

void LookMenu::forget()
{
    m_overview = m_title = m_note = FWeakObjectPtr();
    m_rows.fill(FWeakObjectPtr());
    m_details.fill(FWeakObjectPtr());
    m_open = false;
    m_pressed.reset();
    m_focus_pending = false;
}

bool LookMenu::on_button_event(UObject* button)
{
    if (!button || !m_open)
    {
        return false;
    }
    for (int i = 0; i < RowCount; ++i)
    {
        if (button == m_rows[i].Get())
        {
            m_pressed = static_cast<Row>(i);
            return true;
        }
    }
    return false;
}

void LookMenu::open()
{
    m_open = true;
    m_focus_row = Colour;
    show_text(m_title.Get(), "Co-op look");
    show_text(m_note.Get(), k_note);
    for (const auto& row : m_rows)
    {
        set_visible(row.Get(), true);
    }
    refresh();
    rebuild_navigation();
    m_focus_pending = true;
}

void LookMenu::close()
{
    if (!m_open)
    {
        return;
    }
    m_open = false;
    for (const auto& widget : {m_title, m_note})
    {
        set_visible(widget.Get(), false);
    }
    for (int i = 0; i < RowCount; ++i)
    {
        set_visible(m_rows[i].Get(), false);
        set_visible(m_details[i].Get(), false);
    }
    rebuild_navigation();
}

bool LookMenu::tick()
{
    const auto row = std::exchange(m_pressed, std::nullopt);
    if (!m_open)
    {
        return false;
    }
    if (std::exchange(m_focus_pending, false))
    {
        set_keyboard_focus(m_rows[m_focus_row].Get());
    }
    if (!row)
    {
        return false;
    }
    if (*row == Back)
    {
        close();
        return true;
    }
    press(*row);
    return false;
}

void LookMenu::press(Row row)
{
    m_focus_row = row;
    if (row == Colour)
    {
        const std::uint8_t colour = core::colour_from_name(m_config.colour).value_or(core::k_style_auto);
        save(STR("Colour"), m_config.colour, core::colour_name(core::next_colour(colour)));
    }
    else
    {
        const std::uint8_t body = core::body_from_name(m_config.character).value_or(core::k_style_auto);
        save(STR("Character"), m_config.character, core::body_name(core::next_body(body)));
    }
    refresh();
}

void LookMenu::save(const wchar_t* key, std::string& field, const char* value)
{
    field = value;
    if (!platform::ini_write(m_config.path, L"Player", key, field))
    {
        log_warn("config", std::format("could not save {} to GSSCoop.ini", field));
    }
}

void LookMenu::refresh()
{
    const std::uint8_t colour = core::colour_from_name(m_config.colour).value_or(core::k_style_auto);
    const std::uint8_t body = core::body_from_name(m_config.character).value_or(core::k_style_auto);
    const std::string colour_row = std::format("Colour: {}", core::colour_name(colour));
    const std::string body_row = std::format("Character: {}", core::body_label(body));
    if (UObject* button = m_rows[Colour].Get())
    {
        set_label(button, platform::utf8_to_wide(colour_row).c_str());
    }
    if (UObject* button = m_rows[Character].Get())
    {
        set_label(button, platform::utf8_to_wide(body_row).c_str());
    }
    show_text(m_details[Colour].Get(), k_colour_help);
    show_text(m_details[Character].Get(), k_character_help);
}

void LookMenu::rebuild_navigation()
{
    if (UObject* overview = m_overview.Get())
    {
        FunctionCall nav(overview, STR("RebuildNavigation"));
        nav.set("IsEnabled", true);
        nav.invoke();
    }
}

} // namespace gsscoop::game
