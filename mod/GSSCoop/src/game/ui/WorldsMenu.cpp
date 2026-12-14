#include "WorldsMenu.h"

#include "common/Platform.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "MenuStyle.h"
#include "MenuWidgets.h"

#include <format>
#include <iterator>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr float k_name_box_width = 420.f;
constexpr float k_detail_indent = 16.f;
constexpr float k_detail_gap = 6.f;

constexpr const wchar_t* k_labels[] = {
    STR("More..."),
    STR("New world"),
    STR("Host: invite Steam friends"),
    STR("Host: room code"),
    STR("Rename"),
    STR("Delete"),
    STR("Start a new game"),
    STR("Start from a save"),
    STR("Save name"),
    STR("Delete for good"),
    STR("Back"),
};

static_assert(std::size(k_labels) == 11, "one label per WorldsMenu::Button");

void show_text(UObject* block, const std::string& text)
{
    if (block)
    {
        set_text(block, platform::utf8_to_wide(text));
        set_visible(block, !text.empty());
    }
}

std::string joined(const std::string& first, const std::string& second)
{
    return first.empty() ? second : second.empty() ? first : first + " " + second;
}

// Detail lines sit close under their button and a little in from it.
void tuck_under(UObject* slot, UObject* template_button)
{
    UObject* template_slot = template_button ? field_object(template_button, STR("Slot")) : nullptr;
    const auto* padding =
        template_slot ? template_slot->GetValuePtrByPropertyNameInChain<std::array<float, 4>>(STR("Padding")) : nullptr;
    if (!slot || !padding)
    {
        return;
    }
    const std::array<float, 4> tucked{(*padding)[0] + k_detail_indent, 0.f, (*padding)[2],
                                      (*padding)[3] + k_detail_gap};
    FunctionCall pad(slot, STR("SetPadding"));
    pad.set("InPadding", tucked);
    pad.invoke();
}

} // namespace

bool WorldsMenu::build(UObject* overview, std::vector<UObject*>& added)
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
        log_warn("menu", std::format("could not build the co-op worlds screen ({})", what));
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
    for (int i = 0; i < k_rows; ++i)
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
        if (i == SaveName)
        {
            UObject* name_box = make_text_box(tree, templ, STR("World name"), k_name_box_width);
            if (!name_box || !add_to_menu_box(box, name_box, templ))
            {
                return fail("the name box");
            }
            set_visible(name_box, false);
            added.push_back(name_box);
            m_name_box = FWeakObjectPtr(name_box);
        }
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
