#include "MenuWidgets.h"

#include "common/Platform.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "MenuStyle.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <optional>
#include <string_view>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// FText's bytes as a function returns them. We never destroy the parameter block that held them, so
// handing them to the widget moves that one reference rather than sharing it.
using RawText = std::array<std::uint8_t, 0x18>;

// FString as a function returns it: data pointer, length with the terminator, capacity.
struct RawString
{
    const wchar_t* data;
    std::int32_t num;
    std::int32_t max;
};
static_assert(sizeof(RawString) == 16);

constexpr std::uint8_t k_visible = 0;   // ESlateVisibility::Visible
constexpr std::uint8_t k_collapsed = 1; // ESlateVisibility::Collapsed

// A slot property and the setter that also updates the live Slate slot. Writing the property alone
// only takes effect when the panel is rebuilt.
struct SlotField
{
    SlotField(const wchar_t* name, const wchar_t* setter, const char* param, std::size_t size)
        : prop(name, size, {}, true), setter(setter), param(param), size(size)
    {
    }

    PropBase prop; // each kind of slot has only some of these
    const wchar_t* setter;
    const char* param;
    std::size_t size;
};

const SlotField k_slot_fields[] = {
    {STR("Size"), STR("SetSize"), "InSize", 8},           // FSlateChildSize: box slots
    {STR("Padding"), STR("SetPadding"), "InPadding", 16}, // FMargin
    {STR("HorizontalAlignment"), STR("SetHorizontalAlignment"), "InHorizontalAlignment", 1},
    {STR("VerticalAlignment"), STR("SetVerticalAlignment"), "InVerticalAlignment", 1},
    {STR("LayoutData"), STR("SetLayout"), "InLayoutData", 40}, // FAnchorData: canvas slots
    {STR("bAutoSize"), STR("SetAutoSize"), "InbAutoSize", 1},
    {STR("ZOrder"), STR("SetZOrder"), "InZOrder", 4},
};
constexpr std::size_t k_largest_slot_field = 40;

const Prop<std::array<float, 4>> k_padding{L"Padding", Miss::Quiet};
const Prop<RawText> k_button_text{L"Text"}; // MainButton_C

// The layout of a slot of any panel. The slot object itself dies when its widget is removed.
struct SlotLayout
{
    std::array<std::optional<std::array<std::uint8_t, k_largest_slot_field>>, std::size(k_slot_fields)> values;
};

template <class T> void call_setter(UObject* slot, const wchar_t* fn, std::string_view param, T value)
{
    FunctionCall set(slot, fn);
    set.set(param, value);
    set.invoke();
}

template <std::size_t N> bool set_bytes(FunctionCall& call, std::string_view param, const std::uint8_t* data)
{
    std::array<std::uint8_t, N> value;
    std::memcpy(value.data(), data, N);
    return call.set(param, value);
}

bool set_raw(FunctionCall& call, std::string_view param, const std::uint8_t* data, std::size_t size)
{
    switch (size)
    {
    case 1:
        return set_bytes<1>(call, param, data);
    case 4:
        return set_bytes<4>(call, param, data);
    case 8:
        return set_bytes<8>(call, param, data);
    case 16:
        return set_bytes<16>(call, param, data);
    case 40:
        return set_bytes<40>(call, param, data);
    default:
        return false;
    }
}

std::optional<SlotLayout> read_layout(UObject* widget)
{
    UObject* slot = field_object(widget, STR("Slot"));
    if (!slot)
    {
        return std::nullopt;
    }
    SlotLayout layout;
    for (std::size_t i = 0; i < std::size(k_slot_fields); ++i)
    {
        if (const void* p = k_slot_fields[i].prop.address(slot))
        {
            layout.values[i].emplace();
            std::memcpy(layout.values[i]->data(), p, k_slot_fields[i].size);
        }
    }
    return layout;
}

void apply_layout(UObject* slot, const SlotLayout& layout)
{
    for (std::size_t i = 0; i < std::size(k_slot_fields); ++i)
    {
        const SlotField& field = k_slot_fields[i];
        FunctionCall set(slot, field.setter);
        if (layout.values[i] && set_raw(set, field.param, layout.values[i]->data(), field.size))
        {
            set.invoke();
        }
    }
}

UObject* add_child(UObject* panel, UObject* widget)
{
    FunctionCall add(panel, STR("AddChild"));
    add.set("Content", widget);
    return add.invoke() ? add.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::vector<UObject*> children_after(UObject* box, UObject* anchor)
{
    FunctionCall index(box, STR("GetChildIndex"));
    index.set("Content", anchor);
    FunctionCall count(box, STR("GetChildrenCount"));
    std::vector<UObject*> out;
    if (!index.invoke() || !count.invoke())
    {
        return out;
    }
    const int first = index.get<int>("ReturnValue").value_or(-1) + 1;
    const int total = count.get<int>("ReturnValue").value_or(0);
    for (int i = first; first > 0 && i < total; ++i)
    {
        FunctionCall at(box, STR("GetChildAt"));
        at.set("Index", i);
        if (UObject* child = at.invoke() ? at.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr)
        {
            out.push_back(child);
        }
    }
    return out;
}

UObject* text_library()
{
    return find_object_as<UObject>(STR("/Script/Engine.Default__KismetTextLibrary"));
}

std::optional<RawText> make_text(const wchar_t* text)
{
    FunctionCall conv(text_library(), STR("Conv_StringToText"));
    if (!conv.set_string("InString", text) || !conv.invoke())
    {
        return std::nullopt;
    }
    return conv.get<RawText>("ReturnValue");
}

} // namespace

void remove_from_parent(UObject* widget)
{
    FunctionCall remove(widget, STR("RemoveFromParent"));
    remove.invoke();
}

UObject* add_to_menu_box(UObject* box, UObject* widget, UObject* spacing_from)
{
    FunctionCall add(box, STR("AddChildToVerticalBox"));
    add.set("Content", widget);
    UObject* slot = add.invoke() ? add.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    UObject* template_slot = spacing_from ? field_object(spacing_from, STR("Slot")) : nullptr;
    if (template_slot && slot)
    {
        if (const auto padding = k_padding.get(template_slot))
        {
            call_setter(slot, STR("SetPadding"), "InPadding", *padding);
        }
    }
    return slot;
}

UObject* make_menu_button(UObject* overview, const wchar_t* label)
{
    UObject* templ = field_object(overview, STR("LoadGameButton"));
    UObject* box = field_object(overview, STR("MainButtonsVerticalBox"));
    auto* wbl = find_object_as<UObject>(STR("/Script/UMG.Default__WidgetBlueprintLibrary"));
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
    style_button_label(button, templ);
    if (!add_to_menu_box(box, button, templ))
    {
        log_warn("menu", "could not add a button to MainButtonsVerticalBox");
        remove_from_parent(button);
        return nullptr;
    }
    return button;
}

void place_after(UObject* box, UObject* anchor, const std::vector<UObject*>& ours)
{
    if (!box || !anchor)
    {
        return;
    }
    for (UObject* child : children_after(box, anchor))
    {
        const bool mine = std::find(ours.begin(), ours.end(), child) != ours.end();
        const auto layout = mine ? std::nullopt : read_layout(child);
        if (!layout)
        {
            continue;
        }
        FunctionCall remove(box, STR("RemoveChild"));
        remove.set("Content", child);
        FunctionCall add(box, STR("AddChildToVerticalBox"));
        add.set("Content", child);
        if (remove.invoke() && add.invoke())
        {
            if (UObject* slot = add.get<UObject*>("ReturnValue").value_or(nullptr))
            {
                apply_layout(slot, *layout);
            }
        }
    }
}

bool wrap_in_place(UObject* content, UObject* holder, UObject* top)
{
    FunctionCall get_parent(content, STR("GetParent"));
    UObject* parent = get_parent.invoke() ? get_parent.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    const auto layout = parent ? read_layout(content) : std::nullopt;
    if (!layout || !holder || !top)
    {
        return false;
    }
    // Panels have no insert, so everything after content comes out and goes back in after top.
    std::vector<std::pair<UObject*, SlotLayout>> later;
    for (UObject* child : children_after(parent, content))
    {
        if (const auto child_layout = read_layout(child))
        {
            later.emplace_back(child, *child_layout);
            call_setter(parent, STR("RemoveChild"), "Content", child);
        }
    }
    FunctionCall hold(holder, STR("SetContent"));
    const bool held =
        hold.set("Content", content) && hold.invoke() && hold.get<UObject*>("ReturnValue").value_or(nullptr);
    UObject* slot = held ? add_child(parent, top) : nullptr;
    const bool wrapped = slot != nullptr;
    if (!wrapped)
    {
        remove_from_parent(content);
        slot = add_child(parent, content);
    }
    if (slot)
    {
        apply_layout(slot, *layout);
    }
    for (const auto& [child, child_layout] : later)
    {
        if (UObject* child_slot = add_child(parent, child))
        {
            apply_layout(child_slot, child_layout);
        }
    }
    return wrapped;
}

std::array<float, 4> slot_padding(UObject* widget)
{
    UObject* slot = widget ? field_object(widget, STR("Slot")) : nullptr;
    return k_padding.get(slot).value_or(std::array<float, 4>{});
}

void set_slot_padding(UObject* slot, const std::array<float, 4>& padding)
{
    if (slot)
    {
        call_setter(slot, STR("SetPadding"), "InPadding", padding);
    }
}

void set_label(UObject* button, const wchar_t* label)
{
    const auto text = make_text(label);
    if (!text)
    {
        return;
    }
    // PreConstruct copies Text into the inner TextBlock whenever the button is added to a panel.
    k_button_text.set(button, *text);
    if (UObject* block = field_object(button, STR("ButtonText")))
    {
        FunctionCall set(block, STR("SetText"));
        set.set("InText", *text);
        set.invoke();
    }
}

void set_text(UObject* text_block, const std::wstring& text)
{
    if (const auto value = make_text(text.c_str()))
    {
        FunctionCall set(text_block, STR("SetText"));
        set.set("InText", *value);
        set.invoke();
    }
}

void show_text(UObject* text_block, const std::string& text)
{
    if (text_block)
    {
        set_text(text_block, platform::utf8_to_wide(text));
        set_visible(text_block, !text.empty());
    }
}

void set_hint(UObject* text_box, const wchar_t* hint)
{
    if (const auto text = make_text(hint))
    {
        FunctionCall set(text_box, STR("SetHintText"));
        set.set("InText", *text);
        set.invoke();
    }
}

bool show_game_message(UObject* widget, const std::wstring& text, float seconds)
{
    const auto value = widget ? make_text(text.c_str()) : std::nullopt;
    FunctionCall show(widget, STR("ShowMessageOnScreen"));
    return value && show.set("ToShow", *value) && show.set("Duration", seconds) && show.invoke();
}

void set_visible(UObject* widget, bool visible)
{
    if (widget)
    {
        call_setter(widget, STR("SetVisibility"), "InVisibility", visible ? k_visible : k_collapsed);
    }
}

void set_keyboard_focus(UObject* widget)
{
    if (widget)
    {
        FunctionCall focus(widget, STR("SetKeyboardFocus"));
        focus.invoke();
    }
}

std::wstring text_box_text(UObject* text_box)
{
    FunctionCall get(text_box, STR("GetText"));
    const auto text = get.invoke() ? get.get<RawText>("ReturnValue") : std::nullopt;
    FunctionCall conv(text_library(), STR("Conv_TextToString"));
    if (!text || !conv.set("InText", *text) || !conv.invoke())
    {
        return {};
    }
    const auto raw = conv.get<RawString>("ReturnValue");
    if (!raw || !raw->data || raw->num <= 1)
    {
        return {};
    }
    return std::wstring(raw->data, static_cast<std::size_t>(raw->num - 1));
}

std::string text_box_string(UObject* text_box)
{
    // room codes are ASCII; anything else can't match one anyway
    std::string out;
    for (const wchar_t c : text_box_text(text_box))
    {
        out.push_back(c < 0x80 ? static_cast<char>(c) : '?');
    }
    return out;
}

std::vector<HiddenWidget> hide_others(UObject* box, const std::vector<UObject*>& keep)
{
    std::vector<HiddenWidget> hidden;
    FunctionCall count(box, STR("GetChildrenCount"));
    const int total = count.invoke() ? count.get<int>("ReturnValue").value_or(0) : 0;
    for (int i = 0; i < total; ++i)
    {
        FunctionCall at(box, STR("GetChildAt"));
        at.set("Index", i);
        UObject* child = at.invoke() ? at.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
        if (!child || std::find(keep.begin(), keep.end(), child) != keep.end())
        {
            continue;
        }
        FunctionCall get(child, STR("GetVisibility"));
        const auto visibility = get.invoke() ? get.get<std::uint8_t>("ReturnValue") : std::nullopt;
        if (visibility && *visibility != k_collapsed)
        {
            hidden.push_back({FWeakObjectPtr(child), *visibility});
            set_visible(child, false);
        }
    }
    return hidden;
}

void unhide(const std::vector<HiddenWidget>& hidden)
{
    for (const auto& h : hidden)
    {
        if (UObject* widget = h.widget.Get())
        {
            call_setter(widget, STR("SetVisibility"), "InVisibility", h.visibility);
        }
    }
}

} // namespace gsscoop::game
