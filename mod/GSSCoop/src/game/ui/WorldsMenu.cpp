#include "WorldsMenu.h"

#include "common/Platform.h"
#include "game/engine/FunctionCall.h"
#include "MenuWidgets.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

std::string joined(const std::string& first, const std::string& second)
{
    return first.empty() ? second : second.empty() ? first : first + " " + second;
}

} // namespace

void WorldsMenu::forget()
{
    m_overview = m_title = m_note = m_name_box = FWeakObjectPtr();
    m_rows.fill(FWeakObjectPtr());
    m_details.fill(FWeakObjectPtr());
    m_buttons.fill(FWeakObjectPtr());
    m_page = Page::Closed;
    m_pressed.reset();
    m_pressed_row.reset();
    m_focus_pending = false;
    m_choice = Choice{};
    m_feedback.clear();
}

bool WorldsMenu::on_button_event(UObject* button)
{
    if (!button || m_page == Page::Closed)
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
    for (int i = 0; i < k_rows; ++i)
    {
        if (button == m_rows[i].Get())
        {
            m_pressed_row = i;
            return true;
        }
    }
    return false;
}

void WorldsMenu::open(std::vector<core::MenuRow> worlds, const std::string& select, const std::string& note)
{
    m_worlds = std::move(worlds);
    m_feedback = note;
    m_selected = select;
    if (m_first >= m_worlds.size())
    {
        m_first = 0;
    }
    show(selected() ? Page::World : Page::List);
}

void WorldsMenu::show_saves(std::vector<core::MenuRow> saves)
{
    if (m_page == Page::Closed)
    {
        return;
    }
    m_saves = std::move(saves);
    m_first = 0;
    show(Page::Import);
}

void WorldsMenu::close()
{
    show(Page::Closed);
}

WorldsMenu::Choice WorldsMenu::tick()
{
    if (std::exchange(m_focus_pending, false))
    {
        focus();
    }
    if (const auto button = std::exchange(m_pressed, std::nullopt))
    {
        press(*button);
    }
    if (const auto row = std::exchange(m_pressed_row, std::nullopt))
    {
        press_row(*row);
    }
    return std::exchange(m_choice, Choice{});
}

const std::vector<core::MenuRow>& WorldsMenu::listed() const
{
    return m_page == Page::Import ? m_saves : m_worlds;
}

const core::MenuRow* WorldsMenu::selected() const
{
    for (const auto& row : m_worlds)
    {
        if (!m_selected.empty() && row.id == m_selected)
        {
            return &row;
        }
    }
    return nullptr;
}

void WorldsMenu::press(Button button)
{
    const Page page = m_page;
    switch (button)
    {
    case More:
        m_first = m_first + k_rows < listed().size() ? m_first + k_rows : 0;
        show(page);
        break;
    case NewWorld:
        show(Page::New);
        break;
    case HostInvite:
    case HostCode:
        if (const auto* world = selected(); world && world->usable)
        {
            m_choice = Choice{button == HostInvite ? Action::Host : Action::HostCode, world->id, {}};
            set_note("Loading the world...");
        }
        break;
    case Rename:
        show(Page::Rename);
        break;
    case Delete:
        show(Page::Delete);
        break;
    case StartNewGame:
        m_choice = Choice{Action::NewGame, {}, {}};
        break;
    case ImportSave:
        m_choice = Choice{Action::WantSaves, {}, {}};
        break;
    case SaveName:
        if (page == Page::Rename && selected())
        {
            m_choice = Choice{Action::Rename, m_selected, platform::wide_to_utf8(text_box_text(m_name_box.Get()))};
        }
        break;
    case ConfirmDelete:
        if (page == Page::Delete && selected())
        {
            m_choice = Choice{Action::Delete, m_selected, {}};
        }
        break;
    case Back:
        if (page == Page::List)
        {
            m_choice = Choice{Action::Close, {}, {}};
            show(Page::Closed);
        }
        else
        {
            show(page == Page::Import                           ? Page::New
                 : page == Page::Rename || page == Page::Delete ? Page::World
                                                                : Page::List);
        }
        break;
    case ButtonCount:
        break;
    }
}

void WorldsMenu::press_row(int row)
{
    const std::size_t index = m_first + static_cast<std::size_t>(row);
    if (index >= listed().size())
    {
        return;
    }
    if (m_page == Page::List)
    {
        m_selected = m_worlds[index].id;
        show(Page::World);
    }
    else if (m_page == Page::Import)
    {
        m_choice = Choice{Action::Import, m_saves[index].id, {}};
        set_note(std::format("Copying {}...", m_saves[index].label));
    }
}

void WorldsMenu::set_note(const std::string& text)
{
    show_text(m_note.Get(), text);
}

void WorldsMenu::show_rows(const std::vector<core::MenuRow>& rows)
{
    for (int i = 0; i < k_rows; ++i)
    {
        const std::size_t index = m_first + static_cast<std::size_t>(i);
        UObject* button = m_rows[i].Get();
        const bool shown = index < rows.size() && button;
        if (shown)
        {
            set_label(button, platform::utf8_to_wide(rows[index].label).c_str());
        }
        set_visible(button, shown);
        show_text(m_details[i].Get(), shown ? rows[index].detail : std::string());
    }
}

void WorldsMenu::show(Page page)
{
    m_page = page;
    const auto* world = selected();
    if (page == Page::World && !world)
    {
        m_page = page = Page::List;
    }
    const std::string name = world ? world->label : std::string();
    std::string title;
    std::string note;
    switch (page)
    {
    case Page::Closed:
        break;
    case Page::List:
        title = "Co-op worlds";
        note = m_worlds.empty()           ? "No co-op worlds yet. Make one with New world."
               : m_worlds.size() > k_rows ? std::format("Worlds {} to {} of {}.", m_first + 1,
                                                        std::min(m_first + k_rows, m_worlds.size()), m_worlds.size())
                                          : std::string();
        break;
    case Page::World:
        title = name;
        note = world->detail;
        break;
    case Page::New:
        title = "New co-op world";
        note = "Start a new game, or start from one of your saves. The save is copied and the original stays as "
               "it is.";
        break;
    case Page::Import:
        title = "Start from a save";
        note = m_saves.empty() ? "No saves found." : "Pick the save the world starts from.";
        break;
    case Page::Rename:
        title = "Rename '" + name + "'";
        note = "Type the new name, then Save name.";
        break;
    case Page::Delete:
        title = "Delete '" + name + "'?";
        note = "This removes the co-op world and its saves for good. Your single-player saves are not touched.";
        break;
    }
    show_text(m_title.Get(), title);
    set_note(joined(std::exchange(m_feedback, std::string()), note));
    const bool lists = page == Page::List || page == Page::Import;
    if (lists)
    {
        show_rows(listed());
    }
    else
    {
        show_rows({});
    }
    const bool can_host = page == Page::World && world && world->usable;
    const auto on = [&](Button b, bool visible) { set_visible(m_buttons[b].Get(), visible); };
    on(More, lists && listed().size() > k_rows);
    on(NewWorld, page == Page::List);
    on(HostInvite, can_host);
    on(HostCode, can_host);
    on(Rename, page == Page::World);
    on(Delete, page == Page::World);
    on(StartNewGame, page == Page::New);
    on(ImportSave, page == Page::New);
    on(SaveName, page == Page::Rename);
    on(ConfirmDelete, page == Page::Delete);
    on(Back, page != Page::Closed);
    set_visible(m_name_box.Get(), page == Page::Rename);
    if (page == Page::Rename && m_name_box.Get())
    {
        set_text(m_name_box.Get(), platform::utf8_to_wide(name));
    }
    rebuild_navigation();
    m_focus_pending = page != Page::Closed;
}

void WorldsMenu::rebuild_navigation()
{
    if (UObject* overview = m_overview.Get())
    {
        FunctionCall nav(overview, STR("RebuildNavigation"));
        nav.set("IsEnabled", true);
        nav.invoke();
    }
}

void WorldsMenu::focus()
{
    const bool has_rows = m_first < listed().size();
    const auto* world = selected();
    UObject* target = nullptr;
    switch (m_page)
    {
    case Page::Closed:
        return;
    case Page::List:
        target = has_rows ? m_rows[0].Get() : m_buttons[NewWorld].Get();
        break;
    case Page::World:
        target = world && world->usable ? m_buttons[HostInvite].Get() : m_buttons[Rename].Get();
        break;
    case Page::New:
        target = m_buttons[StartNewGame].Get();
        break;
    case Page::Import:
        target = has_rows ? m_rows[0].Get() : m_buttons[Back].Get();
        break;
    case Page::Rename:
        target = m_name_box.Get();
        break;
    case Page::Delete:
        target = m_buttons[Back].Get();
        break;
    }
    set_keyboard_focus(target);
}

} // namespace gsscoop::game
