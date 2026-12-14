#include "KeyBinds.h"

namespace gsscoop::platform
{
namespace
{

constexpr KeyChord k_f6{0x75};
constexpr KeyChord k_f8{0x77};
constexpr KeyChord k_left_alt{0xA4};
constexpr KeyChord k_shift_f6{0x75, false, true, false};
constexpr KeyChord k_middle_mouse{0x04};
// T and Enter are the game's (tips, menus).
constexpr KeyChord k_y{'Y'};

constexpr std::array<KeyActionInfo, k_key_action_count> k_actions{{
    {KeyAction::Host, L"Host", "Host", "Start hosting your game. Press again to end the session.", k_f6, false},
    {KeyAction::Join, L"Join", "Join without Steam", "Join HostAddress without Steam. Press again to end the session.",
     k_f8, false},
    {KeyAction::PlayerList, L"PlayerList", "Player list (hold)", "Hold to show the player list with ping.", k_left_alt,
     true},
    {KeyAction::WriteState, L"WriteState", "Write state to log",
     "Write the session's state to the log, for bug reports.", k_shift_f6, false},
    {KeyAction::Mark, L"Mark", "Place marker",
     "Put a marker on what you look at for every player to see. Look at nothing nearby to take it away.",
     k_middle_mouse, false},
    {KeyAction::Chat, L"Chat", "Chat", "Type to the other players. Enter sends, Esc cancels.", k_y, false},
}};

} // namespace

const std::array<KeyActionInfo, k_key_action_count>& key_actions()
{
    return k_actions;
}

const KeyActionInfo& key_action_info(KeyAction action)
{
    return k_actions[static_cast<std::size_t>(action)];
}

KeyBinds KeyBinds::defaults()
{
    KeyBinds binds;
    for (const auto& info : k_actions)
    {
        binds[info.action] = info.default_key;
    }
    return binds;
}

std::string key_clash(const KeyBinds& binds, KeyAction action)
{
    const KeyChord& chord = binds[action];
    if (chord.empty())
    {
        return {};
    }
    for (const auto& info : k_actions)
    {
        if (info.action != action && binds[info.action] == chord)
        {
            return info.label;
        }
    }
    return known_key_use(chord);
}

std::string key_summary(const KeyBinds& binds)
{
    std::string text;
    for (const auto& info : k_actions)
    {
        if (binds[info.action].empty())
        {
            continue;
        }
        text += (text.empty() ? "" : ", ") + key_name(binds[info.action]) + " " + info.label;
    }
    return text.empty() ? "no co-op keys" : text;
}

bool KeyCapture::lone_modifier(int key, Modifiers mods)
{
    return is_modifier_key(key) && (int{mods.ctrl} + int{mods.shift} + int{mods.alt}) == 1;
}

} // namespace gsscoop::platform
