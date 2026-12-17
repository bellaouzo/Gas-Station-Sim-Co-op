// MenuWidgets' text: labels, text blocks and text boxes, through the engine's FText.
#include "common/Platform.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "MenuWidgets.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <Unreal/UObject.hpp>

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

const Prop<RawText> k_button_text{L"Text"}; // MainButton_C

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

} // namespace gsscoop::game
