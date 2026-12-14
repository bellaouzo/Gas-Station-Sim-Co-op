#include "KeyNames.h"

#include "common/Ini.h"

#include <array>
#include <cctype>

namespace gsscoop::platform
{
namespace
{

struct KeyName
{
    int key;
    const char* name;
};

// Letters and digits are filled in by key_from_name and name_of.
constexpr KeyName k_names[] = {
    {0x70, "F1"},
    {0x71, "F2"},
    {0x72, "F3"},
    {0x73, "F4"},
    {0x74, "F5"},
    {0x75, "F6"},
    {0x76, "F7"},
    {0x77, "F8"},
    {0x78, "F9"},
    {0x79, "F10"},
    {0x7A, "F11"},
    {0x7B, "F12"},
    {0x60, "Numpad0"},
    {0x61, "Numpad1"},
    {0x62, "Numpad2"},
    {0x63, "Numpad3"},
    {0x64, "Numpad4"},
    {0x65, "Numpad5"},
    {0x66, "Numpad6"},
    {0x67, "Numpad7"},
    {0x68, "Numpad8"},
    {0x69, "Numpad9"},
    {0x6A, "NumpadMultiply"},
    {0x6B, "NumpadAdd"},
    {0x6D, "NumpadSubtract"},
    {0x6E, "NumpadDecimal"},
    {0x6F, "NumpadDivide"},
    {0x2D, "Insert"},
    {0x2E, "Delete"},
    {0x24, "Home"},
    {0x23, "End"},
    {0x21, "PageUp"},
    {0x22, "PageDown"},
    {0x26, "Up"},
    {0x28, "Down"},
    {0x25, "Left"},
    {0x27, "Right"},
    {0x20, "Space"},
    {0x09, "Tab"},
    {0x0D, "Enter"},
    {0x08, "Backspace"},
    {0x14, "CapsLock"},
    {0x13, "Pause"},
    {0x91, "ScrollLock"},
    {0xA0, "LeftShift"},
    {0xA1, "RightShift"},
    {0xA2, "LeftCtrl"},
    {0xA3, "RightCtrl"},
    {0xA4, "LeftAlt"},
    {0xA5, "RightAlt"},
    {0xC0, "Tilde"},
    {0xBD, "Minus"},
    {0xBB, "Equals"},
    {0xDB, "LeftBracket"},
    {0xDD, "RightBracket"},
    {0xDC, "Backslash"},
    {0xBA, "Semicolon"},
    {0xDE, "Apostrophe"},
    {0xBC, "Comma"},
    {0xBE, "Period"},
    {0xBF, "Slash"},
    {0x04, "MiddleMouse"},
    {0x05, "Mouse4"},
    {0x06, "Mouse5"},
};

constexpr auto k_bindable = [] {
    std::array<int, 26 + 10 + std::size(k_names)> keys{};
    std::size_t n = 0;
    for (int c = 'A'; c <= 'Z'; ++c)
    {
        keys[n++] = c;
    }
    for (int c = '0'; c <= '9'; ++c)
    {
        keys[n++] = c;
    }
    for (const auto& entry : k_names)
    {
        keys[n++] = entry.key;
    }
    return keys;
}();

struct Alias
{
    const char* name;
    int key;
};

constexpr Alias k_aliases[] = {
    {"Del", 0x2E},    {"Ins", 0x2D},    {"PgUp", 0x21},  {"PgDn", 0x22},      {"Return", 0x0D}, {"SpaceBar", 0x20},
    {"LShift", 0xA0}, {"RShift", 0xA1}, {"LCtrl", 0xA2}, {"RCtrl", 0xA3},     {"LAlt", 0xA4},   {"RAlt", 0xA5},
    {"Alt", 0xA4},    {"Shift", 0xA0},  {"Ctrl", 0xA2},  {"Backquote", 0xC0}, {"Grave", 0xC0},
};

// What the game, Windows, Steam and UE4SS use. any_modifiers: it fires whatever else is held. F5 and F9
// were seen to; the game's other keys are assumed to.
struct KnownUse
{
    int key;
    bool ctrl;
    bool any_modifiers;
    const char* what;
};

constexpr KnownUse k_known[] = {
    {'W', false, true, "the game (walking)"},
    {'A', false, true, "the game (walking)"},
    {'S', false, true, "the game (walking)"},
    {'D', false, true, "the game (walking)"},
    {'B', false, true, "the game"},
    {'C', false, true, "the game"},
    {'E', false, true, "the game (use)"},
    {'F', false, true, "the game"},
    {'H', false, true, "the game"},
    {'I', false, true, "the game"},
    {'L', false, true, "the game"},
    {'M', false, true, "the game"},
    {'P', false, true, "the game's photo mode"},
    {'Q', false, true, "the game"},
    {'R', false, true, "the game"},
    {'T', false, true, "the game"},
    {'V', false, true, "the game"},
    {'X', false, true, "the game"},
    {'Z', false, true, "the game"},
    {0x09, false, true, "the game's circle menu"},
    {0x0D, false, true, "the game's menus"},
    {0x20, false, true, "the game"},
    {0xA0, false, true, "the game"},
    {0x70, false, true, "the game (hide HUD)"},
    {0x74, false, true, "the game's quick save"},
    {0x76, false, true, "the game's bug report"},
    {0x78, false, true, "the game's quick load"},
    {0x79, false, true, "Windows"},
    {0x7B, false, true, "Steam screenshots"},
    {0xC0, false, true, "the UE4SS console"},
    {'O', true, false, "the UE4SS window"},
    {'J', true, false, "UE4SS"},
    {'H', true, false, "UE4SS"},
    {'R', true, false, "UE4SS"},
    {0x67, true, false, "UE4SS"},
    {0x68, true, false, "UE4SS"},
    {0x69, true, false, "UE4SS"},
};

std::string squeezed(std::string_view text)
{
    std::string out;
    for (const char c : text)
    {
        if (c != ' ' && c != '\t')
        {
            out += c;
        }
    }
    return out;
}

std::optional<int> key_from_name(std::string_view name)
{
    if (name.size() == 1)
    {
        const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
        {
            return c;
        }
        return std::nullopt;
    }
    for (const auto& entry : k_names)
    {
        if (same_text(name, entry.name))
        {
            return entry.key;
        }
    }
    for (const auto& alias : k_aliases)
    {
        if (same_text(name, alias.name))
        {
            return alias.key;
        }
    }
    return std::nullopt;
}

std::string name_of(int key)
{
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
    {
        return std::string(1, static_cast<char>(key));
    }
    for (const auto& entry : k_names)
    {
        if (entry.key == key)
        {
            return entry.name;
        }
    }
    return "None";
}

bool is_ctrl(int key)
{
    return key == 0xA2 || key == 0xA3;
}
bool is_shift(int key)
{
    return key == 0xA0 || key == 0xA1;
}
bool is_alt(int key)
{
    return key == 0xA4 || key == 0xA5;
}

// A chord whose key is itself a modifier never also lists that modifier.
KeyChord normalized(KeyChord chord)
{
    chord.ctrl = chord.ctrl && !is_ctrl(chord.key);
    chord.shift = chord.shift && !is_shift(chord.key);
    chord.alt = chord.alt && !is_alt(chord.key);
    return chord;
}

} // namespace

std::optional<KeyChord> parse_key(std::string_view text)
{
    const std::string all = squeezed(text);
    std::string_view rest = all;
    if (same_text(rest, "None"))
    {
        return KeyChord{};
    }
    KeyChord chord;
    while (true)
    {
        const auto plus = rest.find('+');
        if (plus == std::string_view::npos)
        {
            break;
        }
        const std::string_view part = rest.substr(0, plus);
        if (same_text(part, "Ctrl") || same_text(part, "Control"))
        {
            chord.ctrl = true;
        }
        else if (same_text(part, "Shift"))
        {
            chord.shift = true;
        }
        else if (same_text(part, "Alt"))
        {
            chord.alt = true;
        }
        else
        {
            return std::nullopt;
        }
        rest.remove_prefix(plus + 1);
    }
    const auto key = key_from_name(rest);
    if (!key)
    {
        return std::nullopt;
    }
    chord.key = *key;
    return normalized(chord);
}

std::string key_name(const KeyChord& chord)
{
    if (chord.empty())
    {
        return "None";
    }
    std::string text;
    if (chord.ctrl)
    {
        text += "Ctrl+";
    }
    if (chord.shift)
    {
        text += "Shift+";
    }
    if (chord.alt)
    {
        text += "Alt+";
    }
    return text + name_of(chord.key);
}

std::span<const int> bindable_keys()
{
    return k_bindable;
}

bool is_modifier_key(int key)
{
    return is_ctrl(key) || is_shift(key) || is_alt(key);
}

bool modifiers_match(const KeyChord& chord, Modifiers held)
{
    return (is_ctrl(chord.key) || chord.ctrl == held.ctrl) && (is_shift(chord.key) || chord.shift == held.shift) &&
           (is_alt(chord.key) || chord.alt == held.alt);
}

std::string known_key_use(const KeyChord& chord)
{
    if (chord.empty())
    {
        return {};
    }
    for (const auto& use : k_known)
    {
        if (use.key != chord.key)
        {
            continue;
        }
        if (use.any_modifiers || (chord.ctrl == use.ctrl && !chord.shift && !chord.alt))
        {
            return use.what;
        }
    }
    return {};
}

} // namespace gsscoop::platform
