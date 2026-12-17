// WorldsMenu's widgets: the title, note, rows, name box and buttons.
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "MenuStyle.h"
#include "MenuWidgets.h"
#include "WorldsMenu.h"

#include <format>
#include <iterator>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr float k_name_box_width = 420.f;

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
    const auto add_text = [&](MenuText kind) -> UObject* {
        UObject* text = add_menu_text(tree, box, templ, kind);
        if (text)
        {
            added.push_back(text);
        }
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
    UObject* title = add_text(MenuText::Title);
    UObject* note = add_text(MenuText::Note);
    if (!title || !note)
    {
        return fail("text");
    }
    m_title = FWeakObjectPtr(title);
    m_note = FWeakObjectPtr(note);
    for (int i = 0; i < k_rows; ++i)
    {
        UObject* row = add_button(STR(""));
        UObject* detail = row ? add_text(MenuText::Detail) : nullptr;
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

} // namespace gsscoop::game
