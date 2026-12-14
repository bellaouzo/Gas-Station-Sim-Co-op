#pragma once
// The co-op keys: what each does, its default and its [Keys] name in GSSCoop.ini, and reading them from
// polled key states. No Windows calls here; the caller passes a held(virtual_key) function.
#include "KeyNames.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <string>
#include <vector>

namespace gsscoop::platform
{

enum class KeyAction
{
    Host,
    Join,
    PlayerList,
    WriteState,
    Mark,
    Chat,
};

constexpr std::size_t k_key_action_count = 6;

struct KeyActionInfo
{
    KeyAction action;
    const wchar_t* ini_key;
    const char* label;
    const char* help;
    KeyChord default_key;
    bool hold; // acts while held, not on the press
};

const std::array<KeyActionInfo, k_key_action_count>& key_actions();
const KeyActionInfo& key_action_info(KeyAction action);

struct KeyBinds
{
    std::array<KeyChord, k_key_action_count> keys;

    static KeyBinds defaults();
    const KeyChord& operator[](KeyAction action) const { return keys[static_cast<std::size_t>(action)]; }
    KeyChord& operator[](KeyAction action) { return keys[static_cast<std::size_t>(action)]; }
    bool operator==(const KeyBinds&) const = default;
};

// Who else uses action's key: another co-op key ("Join"), or something known_key_use names. Empty when free.
std::string key_clash(const KeyBinds& binds, KeyAction action);

// "F6 host, F8 join", for the log.
std::string key_summary(const KeyBinds& binds);

// Turns polled key states into presses. A press needs exactly the chord's modifiers, so Shift+F6 does not
// also fire F6.
class KeyPoller
{
  public:
    // Takes the keys as they are now, so a key already down does not count as a press. Call it whenever the
    // binds change.
    template <class Held> void sync(const Held& held)
    {
        for (const int key : bindable_keys())
        {
            m_down[key] = held(key);
        }
    }

    // The press actions whose key went down since the last poll.
    template <class Held> std::vector<KeyAction> poll(const KeyBinds& binds, const Held& held)
    {
        const Modifiers mods = modifiers_held(held);
        std::vector<KeyAction> pressed;
        std::bitset<256> now;
        for (const auto& info : key_actions())
        {
            const KeyChord& chord = binds[info.action];
            if (chord.empty() || chord.key >= 256)
            {
                continue;
            }
            now[chord.key] = held(chord.key);
            if (!info.hold && now[chord.key] && !m_down[chord.key] && modifiers_match(chord, mods))
            {
                pressed.push_back(info.action);
            }
        }
        for (const auto& info : key_actions())
        {
            if (const int key = binds[info.action].key; key > 0 && key < 256)
            {
                m_down[key] = now[key];
            }
        }
        return pressed;
    }

  private:
    std::bitset<256> m_down;
};

// A hold key is down with at least its modifiers.
template <class Held> bool chord_held(const KeyChord& chord, const Held& held)
{
    if (chord.empty() || !held(chord.key))
    {
        return false;
    }
    const Modifiers mods = modifiers_held(held);
    return (!chord.ctrl || mods.ctrl) && (!chord.shift || mods.shift) && (!chord.alt || mods.alt);
}

// Waits for the next key for a rebind. A key with modifiers counts when the key goes down; a modifier on
// its own counts when it is let go with nothing pressed in between. Escape cancels.
class KeyCapture
{
  public:
    enum class Result
    {
        Waiting,
        Got,
        Cancelled,
    };

    struct Step
    {
        Result result{Result::Waiting};
        KeyChord chord;
    };

    template <class Held> void start(const Held& held)
    {
        for (const int key : bindable_keys())
        {
            m_down[key] = held(key);
        }
        m_down[k_escape_key] = held(k_escape_key);
        m_lone = 0;
    }

    template <class Held> Step poll(const Held& held)
    {
        const bool escape = held(k_escape_key);
        const bool escape_pressed = escape && !m_down[k_escape_key];
        m_down[k_escape_key] = escape;
        if (escape_pressed)
        {
            return {Result::Cancelled, {}};
        }
        const Modifiers mods = modifiers_held(held);
        for (const int key : bindable_keys())
        {
            const bool now = held(key);
            const bool was = m_down[key];
            m_down[key] = now;
            if (now == was)
            {
                continue;
            }
            if (!is_modifier_key(key))
            {
                if (now)
                {
                    return {Result::Got, KeyChord{key, mods.ctrl, mods.shift, mods.alt}};
                }
                continue;
            }
            if (now)
            {
                m_lone = lone_modifier(key, mods) ? key : 0;
            }
            else if (m_lone == key)
            {
                return {Result::Got, KeyChord{key}};
            }
        }
        return {};
    }

  private:
    // the only modifier down, so letting it go alone binds it
    static bool lone_modifier(int key, Modifiers mods);

    std::bitset<256> m_down;
    int m_lone{};
};

} // namespace gsscoop::platform
