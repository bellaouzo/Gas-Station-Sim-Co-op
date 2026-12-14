#include "ChatBox.h"

#include "common/Platform.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/players/LocalPlayer.h"
#include "game/ui/hud/ChatPanel.h"
#include "game/ui/MenuStyle.h"
#include "game/ui/MenuWidgets.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr int k_enter = 0x0D;
constexpr int k_escape = 0x1B;
constexpr std::uint8_t k_do_not_lock = 0; // EMouseLockMode
constexpr int k_font_size = 12;
constexpr std::int32_t k_z_order = 50;
constexpr int k_focus_tries = 10;

struct Vec2
{
    float x, y;
};

struct Anchors
{
    Vec2 min, max;
};

const Prop<UObject*> k_my_hud{L"MyHUD"};                 // APlayerController
const Prop<UObject*> k_overlay_ref{L"PlayerOverlayRef"}; // AGSS_NewHud
const ArrayLayout k_focused_widgets{L"FocusedWidgets", sizeof(void*)};
const Prop<UObject*> k_widget_tree{L"WidgetTree"}; // UUserWidget
const Prop<UObject*> k_root_widget{L"RootWidget"}; // UWidgetTree

UObject* widget_library()
{
    return find_object_as<UObject>(STR("/Script/UMG.Default__WidgetBlueprintLibrary"));
}

UObject* layout_library()
{
    return find_object_as<UObject>(STR("/Script/UMG.Default__WidgetLayoutLibrary"));
}

bool held(int key)
{
    return platform::key_held(key) && platform::own_window_has_focus();
}

bool ask(UObject* widget, const wchar_t* function)
{
    FunctionCall call(widget, function);
    return call.invoke() && call.get<bool>("ReturnValue").value_or(false);
}

// The pause menu, the PC and the game's other screens show the cursor, and the HUD lists the widgets that
// took the input.
bool game_menu_open(UObject* controller)
{
    if (read_bool_property(controller, STR("bShowMouseCursor")).value_or(false))
    {
        return true;
    }
    UObject* hud = k_my_hud.object(controller);
    const RawArray* focused = hud ? k_focused_widgets.array(hud) : nullptr;
    return focused && focused->num > 0;
}

UObject* overlay_of(UObject* controller)
{
    UObject* hud = k_my_hud.object(controller);
    return hud ? k_overlay_ref.object(hud) : nullptr;
}

std::string class_of(UObject* obj)
{
    const std::string path = obj ? class_path(obj) : std::string("none");
    const std::size_t dot = path.find_last_of('.');
    return dot == std::string::npos ? path : path.substr(dot + 1);
}

// The overlay's canvas is CanvasPanel_16, but the root of the live tree isn't always it, so look it up by
// name first and then walk the panels below the root.
UObject* find_canvas(UObject* tree, UObject* root)
{
    if (root && is_a(root, L"CanvasPanel"))
    {
        return root;
    }
    UObject* named = find_child(tree, L"CanvasPanel_16");
    if (named && is_a(named, L"CanvasPanel"))
    {
        return named;
    }
    std::vector<UObject*> queue{root};
    for (std::size_t i = 0; i < queue.size() && i < 256; ++i)
    {
        UObject* widget = queue[i];
        if (!widget || !is_a(widget, L"PanelWidget"))
        {
            continue;
        }
        if (is_a(widget, L"CanvasPanel"))
        {
            return widget;
        }
        FunctionCall count(widget, STR("GetChildrenCount"));
        const int n = count.invoke() ? count.get<std::int32_t>("ReturnValue").value_or(0) : 0;
        for (int c = 0; c < n; ++c)
        {
            FunctionCall child(widget, STR("GetChildAt"));
            if (child.set<std::int32_t>("Index", c) && child.invoke())
            {
                queue.push_back(child.get<UObject*>("ReturnValue").value_or(nullptr));
            }
        }
    }
    return nullptr;
}

template <class T> bool call_slot(UObject* slot, const wchar_t* function, std::string_view param, T value)
{
    FunctionCall call(slot, function);
    return call.set(param, value) && call.invoke();
}

} // namespace

bool ChatBox::open()
{
    if (m_state != State::Closed)
    {
        return true;
    }
    UObject* controller = find_local_controller();
    if (m_broken || !controller || game_menu_open(controller))
    {
        return false;
    }
    UObject* overlay = overlay_of(controller);
    if (!overlay || !ask(overlay, STR("IsVisible")))
    {
        log_verbose("chat", "the HUD overlay is hidden; the chat box stays closed");
        return false;
    }
    UObject* box = m_overlay.Get() == overlay ? m_box.Get() : nullptr;
    box = box ? box : make_box(overlay);
    if (!box)
    {
        return false;
    }
    m_controller = FWeakObjectPtr(controller);
    place(controller);
    set_text(box, L"");
    set_visible(box, true);
    FunctionCall mode(widget_library(), STR("SetInputMode_UIOnlyEx"));
    if (!mode.set<UObject*>("PlayerController", controller) || !mode.set<UObject*>("InWidgetToFocus", box) ||
        !mode.set<std::uint8_t>("InMouseLockMode", k_do_not_lock) || !mode.invoke())
    {
        set_visible(box, false);
        fail("can't take the input with SetInputMode_UIOnlyEx");
        return false;
    }
    set_keyboard_focus(box);
    m_state = State::Typing;
    m_had_focus = false;
    m_focus_tries = 0;
    m_enter_down = held(k_enter);
    m_escape_down = held(k_escape);
    return true;
}

UObject* ChatBox::make_box(UObject* overlay)
{
    UObject* tree = k_widget_tree.object(overlay);
    UObject* root = tree ? k_root_widget.object(tree) : nullptr;
    UObject* canvas = tree ? find_canvas(tree, root) : nullptr;
    if (!canvas)
    {
        // Not sticky: the overlay may still be building its tree, so the next press tries again.
        if (!m_warned_canvas)
        {
            log_warn("chat", std::format("no canvas panel in the HUD overlay yet (widget tree {}, root {}); the "
                                         "chat box tries again on the next press",
                                         tree ? "found" : "missing", class_of(root)));
        }
        m_warned_canvas = true;
        return nullptr;
    }
    root = canvas;
    UObject* box = make_widget(tree, STR("/Script/UMG.EditableTextBox"));
    if (!box)
    {
        fail("can't make an EditableTextBox");
        return nullptr;
    }
    // Enter would otherwise drop the keyboard focus before the box is read and hidden.
    write_bool_property(box, STR("ClearKeyboardFocusOnCommit"), false);
    style_hud_text_box(box, k_font_size);
    set_hint(box, L"Say something. Enter sends, Esc cancels");
    set_visible(box, false);
    FunctionCall add(root, STR("AddChildToCanvas"));
    UObject* slot = add.set<UObject*>("Content", box) && add.invoke()
                        ? add.get<UObject*>("ReturnValue").value_or(nullptr)
                        : nullptr;
    if (!slot)
    {
        fail("can't add the chat box to the HUD overlay's canvas");
        return nullptr;
    }
    m_overlay = FWeakObjectPtr(overlay);
    m_box = FWeakObjectPtr(box);
    m_slot = FWeakObjectPtr(slot);
    log_info("chat", std::format("chat box added to the HUD overlay ({})", class_of(root)));
    return box;
}

// The panel is laid out in 1080p pixels scaled by the screen height (HudCanvas); the canvas slot is in Slate
// units, which are pixels over the viewport's DPI scale.
void ChatBox::place(UObject* controller)
{
    UObject* slot = m_slot.Get();
    FunctionCall size(layout_library(), STR("GetViewportSize"));
    FunctionCall scale(layout_library(), STR("GetViewportScale"));
    if (!slot || !size.set<UObject*>("WorldContextObject", controller) || !size.invoke() ||
        !scale.set<UObject*>("WorldContextObject", controller) || !scale.invoke())
    {
        return;
    }
    const float height = size.get<Vec2>("ReturnValue").value_or(Vec2{0.f, 1080.f}).y;
    const float dpi = std::max(scale.get<float>("ReturnValue").value_or(1.f), 0.1f);
    const float k = std::max(0.75f, height / 1080.f) / dpi;
    call_slot(slot, STR("SetAnchors"), "InAnchors", Anchors{{0.f, 1.f}, {0.f, 1.f}});
    call_slot(slot, STR("SetAlignment"), "InAlignment", Vec2{0.f, 1.f});
    call_slot(slot, STR("SetPosition"), "InPosition", Vec2{k_chat_left * k, -k_chat_box_bottom * k});
    call_slot(slot, STR("SetSize"), "InSize", Vec2{k_chat_width * k, k_chat_box_height * k});
    call_slot(slot, STR("SetZOrder"), "InZOrder", k_z_order);
}

ChatBox::Step ChatBox::tick()
{
    if (m_state == State::Closed)
    {
        return {};
    }
    UObject* controller = m_controller.Get();
    UObject* box = m_box.Get();
    if (!controller || !box)
    {
        forget();
        return {Outcome::Cancelled, {}};
    }
    const bool enter = held(k_enter);
    const bool escape = held(k_escape);
    const bool enter_pressed = enter && !m_enter_down;
    const bool escape_pressed = escape && !m_escape_down;
    m_enter_down = enter;
    m_escape_down = escape;
    if (m_state == State::Releasing)
    {
        if (!enter && !escape)
        {
            give_back();
            m_state = State::Closed;
        }
        return {};
    }
    if (lost_to_game(controller, box))
    {
        log_info("chat", "the chat box lost the input to the game; closed it");
        close();
        return {Outcome::Cancelled, {}};
    }
    if (enter_pressed)
    {
        Step step{Outcome::Sent, text_box_text(box)};
        hide();
        m_state = State::Releasing;
        return step;
    }
    if (escape_pressed)
    {
        hide();
        m_state = State::Releasing;
        return {Outcome::Cancelled, {}};
    }
    return {};
}

bool ChatBox::lost_to_game(UObject* controller, UObject* box)
{
    if (game_menu_open(controller))
    {
        return true;
    }
    UObject* overlay = m_overlay.Get();
    if (!overlay || !ask(overlay, STR("IsVisible")))
    {
        return true;
    }
    // The text box's inner editable text holds the focus, so the box itself only has focused descendants.
    if (ask(box, STR("HasKeyboardFocus")) || ask(box, STR("HasFocusedDescendants")))
    {
        m_had_focus = true;
        return false;
    }
    if (!m_had_focus)
    {
        // A box made visible this frame may not take the focus yet.
        if (m_focus_tries++ < k_focus_tries)
        {
            set_keyboard_focus(box);
        }
        return false;
    }
    return platform::own_window_has_focus();
}

void ChatBox::hide()
{
    if (UObject* box = m_box.Get())
    {
        set_text(box, L"");
        set_visible(box, false);
    }
}

// Not while a game menu is up: that menu set its own input mode.
void ChatBox::give_back()
{
    UObject* controller = m_controller.Get();
    if (!controller || game_menu_open(controller))
    {
        return;
    }
    FunctionCall mode(widget_library(), STR("SetInputMode_GameOnly"));
    if (!mode.set<UObject*>("PlayerController", controller) || !mode.invoke())
    {
        log_error("chat", "can't give the input back with SetInputMode_GameOnly");
    }
}

void ChatBox::close()
{
    if (m_state == State::Closed)
    {
        return;
    }
    hide();
    give_back();
    m_state = State::Closed;
}

void ChatBox::forget()
{
    m_controller = FWeakObjectPtr();
    m_overlay = FWeakObjectPtr();
    m_box = FWeakObjectPtr();
    m_slot = FWeakObjectPtr();
    m_state = State::Closed;
}

void ChatBox::fail(const std::string& why)
{
    if (!m_broken)
    {
        log_error("chat", why + "; text chat can't be typed in this game build, lines still show");
    }
    m_broken = true;
}

} // namespace gsscoop::game
