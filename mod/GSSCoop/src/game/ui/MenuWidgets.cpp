#include "MenuWidgets.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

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

// A VerticalBoxSlot's layout. The slot object itself dies when its widget is removed.
struct SlotLayout
{
    std::array<std::uint8_t, 8> size{}; // FSlateChildSize
    std::array<float, 4> padding{};     // FMargin
    std::uint8_t h_align{};
    std::uint8_t v_align{};
};

template <class T> void read_field(UObject* obj, const wchar_t* name, T& out)
{
    if (const T* p = obj->GetValuePtrByPropertyNameInChain<T>(name))
    {
        out = *p;
    }
}

template <class T> void call_setter(UObject* slot, const wchar_t* fn, std::string_view param, T value)
{
    FunctionCall set(slot, fn);
    set.set(param, value);
    set.invoke();
}

std::optional<SlotLayout> read_layout(UObject* widget)
{
    UObject* slot = field_object(widget, STR("Slot"));
    if (!slot)
    {
        return std::nullopt;
    }
    SlotLayout layout;
    read_field(slot, STR("Size"), layout.size);
    read_field(slot, STR("Padding"), layout.padding);
    read_field(slot, STR("HorizontalAlignment"), layout.h_align);
    read_field(slot, STR("VerticalAlignment"), layout.v_align);
    return layout;
}

void apply_layout(UObject* slot, const SlotLayout& layout)
{
    call_setter(slot, STR("SetSize"), "InSize", layout.size);
    call_setter(slot, STR("SetPadding"), "InPadding", layout.padding);
    call_setter(slot, STR("SetHorizontalAlignment"), "InHorizontalAlignment", layout.h_align);
    call_setter(slot, STR("SetVerticalAlignment"), "InVerticalAlignment", layout.v_align);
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
    return UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr,
                                                      STR("/Script/Engine.Default__KismetTextLibrary"));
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

void set_label(UObject* button, const wchar_t* label)
{
    const auto text = make_text(label);
    if (!text)
    {
        return;
    }
    // PreConstruct copies Text into the inner TextBlock whenever the button is added to a panel.
    if (auto* field = button->GetValuePtrByPropertyNameInChain<RawText>(STR("Text")))
    {
        *field = *text;
    }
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

std::string text_box_string(UObject* text_box)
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
    // room codes are ASCII; anything else can't match one anyway
    std::string out;
    for (std::int32_t i = 0; i + 1 < raw->num; ++i)
    {
        const wchar_t c = raw->data[i];
        out.push_back(c < 0x80 ? static_cast<char>(c) : '?');
    }
    return out;
}

} // namespace gsscoop::game
