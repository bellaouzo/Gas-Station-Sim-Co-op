#pragma once
// What MenuStyle.cpp and MenuPanels.cpp both style their widgets with: colours, property text and setters.
#include "game/engine/FunctionCall.h"
#include "hud/HudStyle.h"

#include <optional>
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

struct Linear
{
    float r, g, b, a;
};

Linear linear(Color c);
// A property of obj as export text, and back.
std::optional<std::string> read_text(RC::Unreal::UObject* obj, const char* name);
bool write_text(RC::Unreal::UObject* obj, const char* name, std::string_view text);
// The Size in an FSlateFontInfo's export text, 0 if it has none.
int font_size(std::string_view font_text);
// A brush's export text for a flat fill in that colour.
std::string fill(float r, float g, float b, float a);
// An FSlateColor's export text.
std::string slate_color(Linear c);
void set_shadow(RC::Unreal::UObject* text, float offset);

template <class T> bool call_with(RC::Unreal::UObject* obj, const wchar_t* fn, std::string_view param, T value)
{
    FunctionCall call(obj, fn);
    return call.set(param, value) && call.invoke();
}

} // namespace gsscoop::game
