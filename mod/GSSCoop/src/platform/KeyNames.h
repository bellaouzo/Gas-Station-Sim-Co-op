#pragma once
// Keys as GSSCoop.ini spells them ("F6", "Shift+F6", "LeftAlt"), held as Windows virtual-key codes.
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace gsscoop::platform
{

struct KeyChord
{
    int key{}; // a virtual-key code; 0 is no key
    bool ctrl{};
    bool shift{};
    bool alt{};

    bool empty() const { return key == 0; }
    bool operator==(const KeyChord&) const = default;
};

constexpr int k_escape_key = 0x1B;

// "None" is the empty chord. Names and modifiers are case-blind and spaces are ignored. Nothing for a
// name the table doesn't know, Escape (it cancels a rebind) and the left and right mouse buttons.
std::optional<KeyChord> parse_key(std::string_view text);
// Ctrl, Shift and Alt in that order, then the key: "Ctrl+Shift+K".
std::string key_name(const KeyChord& chord);

// Every key a chord may use, in table order.
std::span<const int> bindable_keys();
bool is_modifier_key(int key);

struct Modifiers
{
    bool ctrl{};
    bool shift{};
    bool alt{};
};

// held answers for one virtual-key code.
template <class Held> Modifiers modifiers_held(const Held& held)
{
    return {held(0xA2) || held(0xA3), held(0xA0) || held(0xA1), held(0xA4) || held(0xA5)};
}

// The chord's modifiers are exactly those held. A modifier key used as the key itself is not compared.
bool modifiers_match(const KeyChord& chord, Modifiers held);

// What else is known to use the chord: the game, Windows, Steam or UE4SS. Empty when nothing is.
std::string known_key_use(const KeyChord& chord);

} // namespace gsscoop::platform
