#include "KeysMenu.h"

#include "common/Platform.h"
#include "CoopKeys.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "MenuStyle.h"
#include "MenuWidgets.h"

#include <format>
#include <string>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;
using platform::KeyAction;

constexpr const wchar_t* k_labels[] = {
    STR("Reset to defaults"),
    STR("Back"),
};

constexpr const char* k_default_note =
    "Pick a key to change it, then press the new key. Changes are saved and work at once.";

} // namespace

bool KeysMenu::build(UObject* overview, std::vector<UObject*>& added)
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
        log_warn("menu", std::format("could not build the co-op keys screen ({}); change keys in GSSCoop.ini or the "
                                     "Co-op tab",
                                     what));
        return false;
    };
    const auto add_text = [&](MenuText kind, bool tucked) -> UObject* {
        UObject* text = make_menu_text(tree, templ, kind);
        UObject* slot = text ? add_to_menu_box(box, text, templ) : nullptr;
        if (!slot)
        {
            return nullptr;
        }
        if (tucked)
        {
            tuck_under(slot, templ);
        }
        added.push_back(text);
        return text;
    };
    const auto add_button = [&](const wchar_t* label) -> UObject* {
        UObject* button = make_menu_button(overview, label);
        if (button)
        {
            set_visible(button, false);
            added.push_back(button);
        }
        return button;
    };
    if (!tree || !box || !templ)
    {
        return fail("the menu has no button box");
    }
    UObject* title = add_text(MenuText::Title, false);
    UObject* note = add_text(MenuText::Detail, false);
    if (!title || !note)
    {
        return fail("text");
    }
    m_title = FWeakObjectPtr(title);
    m_note = FWeakObjectPtr(note);
    for (std::size_t i = 0; i < m_rows.size(); ++i)
    {
        UObject* row = add_button(STR(""));
        UObject* detail = row ? add_text(MenuText::Detail, true) : nullptr;
        if (!detail)
        {
            return fail("a row");
        }
        m_rows[i] = FWeakObjectPtr(row);
        m_details[i] = FWeakObjectPtr(detail);
    }
    for (int i = 0; i < ButtonCount; ++i)
    {
        UObject* button = add_button(k_labels[i]);
        if (!button)
        {
            return fail("a button");
        }
        m_buttons[i] = FWeakObjectPtr(button);
    }
    m_overview = FWeakObjectPtr(overview);
    return true;
}

void KeysMenu::forget()
{
    if (m_open)
    {
        m_keys.cancel_capture();
    }
    m_overview = m_title = m_note = FWeakObjectPtr();
    m_rows.fill(FWeakObjectPtr());
    m_details.fill(FWeakObjectPtr());
    m_buttons.fill(FWeakObjectPtr());
    m_open = false;
    m_was_capturing = false;
    m_pressed.reset();
    m_pressed_row.reset();
    m_focus_pending = false;
}

bool KeysMenu::on_button_event(UObject* button)
{
    if (!button || !m_open)
    {
        return false;
    }
    for (int i = 0; i < ButtonCount; ++i)
    {
        if (button == m_buttons[i].Get())
        {
            m_pressed = static_cast<Button>(i);
            return true;
        }
    }
    for (std::size_t i = 0; i < m_rows.size(); ++i)
    {
        if (button == m_rows[i].Get())
        {
            m_pressed_row = static_cast<int>(i);
            return true;
        }
    }
    return false;
}

void KeysMenu::open()
{
    m_open = true;
    m_focus_row = -1;
    m_was_capturing = m_keys.capturing().has_value();
    m_opened_at = m_keys.version();
    show_text(m_title.Get(), "Co-op keys");
    for (std::size_t i = 0; i < m_rows.size(); ++i)
    {
        set_visible(m_rows[i].Get(), true);
    }
    for (const auto& button : m_buttons)
    {
        set_visible(button.Get(), true);
    }
    refresh();
    rebuild_navigation();
    m_focus_pending = true;
}

void KeysMenu::close()
{
    if (!m_open)
    {
        return;
    }
    m_keys.cancel_capture();
    m_open = false;
    for (const auto& widget : {m_title, m_note})
    {
        set_visible(widget.Get(), false);
    }
    for (std::size_t i = 0; i < m_rows.size(); ++i)
    {
        set_visible(m_rows[i].Get(), false);
        set_visible(m_details[i].Get(), false);
    }
    for (const auto& button : m_buttons)
    {
        set_visible(button.Get(), false);
    }
    rebuild_navigation();
}

bool KeysMenu::tick(double now)
{
    const auto button = std::exchange(m_pressed, std::nullopt);
    const auto row = std::exchange(m_pressed_row, std::nullopt);
    if (!m_open)
    {
        return false;
    }
    if (std::exchange(m_focus_pending, false))
    {
        focus();
    }
    bool closed = false;
    if (m_was_capturing && (button || row))
    {
        // The key being bound also pressed the focused button (Enter, gamepad A), or a click ended the wait.
        m_keys.cancel_capture();
    }
    else if (row)
    {
        m_focus_row = *row;
        m_keys.start_capture(static_cast<KeyAction>(*row), now);
    }
    else if (button == Reset)
    {
        m_keys.reset_defaults();
    }
    else if (button == Back)
    {
        close();
        closed = true;
    }
    m_was_capturing = m_keys.capturing().has_value();
    if (m_open && m_keys.version() != m_shown)
    {
        refresh();
    }
    return closed;
}

void KeysMenu::refresh()
{
    m_shown = m_keys.version();
    const auto& binds = m_keys.binds();
    const auto capturing = m_keys.capturing();
    for (std::size_t i = 0; i < m_rows.size(); ++i)
    {
        const auto& info = platform::key_actions()[i];
        const std::string label = capturing == info.action
                                      ? std::format("{}: press a key...", info.label)
                                      : std::format("{}: {}", info.label, platform::key_name(binds[info.action]));
        if (UObject* button = m_rows[i].Get())
        {
            set_label(button, platform::utf8_to_wide(label).c_str());
        }
        const std::string clash = platform::key_clash(binds, info.action);
        show_text(m_details[i].Get(),
                  clash.empty() ? std::string(info.help) : std::format("Also used by {}. {}", clash, info.help));
    }
    show_text(m_note.Get(), m_shown == m_opened_at || m_keys.note().empty() ? k_default_note : m_keys.note());
}

void KeysMenu::rebuild_navigation()
{
    if (UObject* overview = m_overview.Get())
    {
        FunctionCall nav(overview, STR("RebuildNavigation"));
        nav.set("IsEnabled", true);
        nav.invoke();
    }
}

void KeysMenu::focus()
{
    const std::size_t row = m_focus_row >= 0 ? static_cast<std::size_t>(m_focus_row) : 0;
    set_keyboard_focus(m_rows[row].Get());
}

} // namespace gsscoop::game
