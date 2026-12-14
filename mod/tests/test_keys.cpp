#include "Check.h"
#include "common/Ini.h"
#include "platform/Config.h"
#include "platform/KeyBinds.h"
#include "platform/KeyNames.h"

#include <bitset>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace gsscoop::platform;

namespace
{

constexpr int k_f6 = 0x75;
constexpr int k_f8 = 0x77;
constexpr int k_left_shift = 0xA0;
constexpr int k_left_ctrl = 0xA2;
constexpr int k_left_alt = 0xA4;

struct FakeKeys
{
    std::bitset<256> down;
    bool operator()(int key) const { return key > 0 && key < 256 && down[key]; }
};

std::filesystem::path fresh_ini(const char* name)
{
    const auto dir = std::filesystem::temp_directory_path() / "gsscoop-tests" / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir / "GSSCoop.ini";
}

} // namespace

TEST(keys_parse_names_and_modifiers)
{
    CHECK(parse_key("F6") == KeyChord{k_f6});
    CHECK(parse_key("f6") == KeyChord{k_f6});
    CHECK(parse_key("Shift+F6") == (KeyChord{k_f6, false, true, false}));
    CHECK(parse_key(" shift + f6 ") == (KeyChord{k_f6, false, true, false}));
    CHECK(parse_key("Ctrl+Alt+K") == (KeyChord{'K', true, false, true}));
    CHECK(parse_key("Control+k") == (KeyChord{'K', true, false, false}));
    CHECK(parse_key("LeftAlt") == KeyChord{k_left_alt});
    CHECK(parse_key("Left Alt") == KeyChord{k_left_alt});
    CHECK(parse_key("Alt") == KeyChord{k_left_alt});
    CHECK(parse_key("7") == KeyChord{'7'});
    CHECK(parse_key("Numpad5") == KeyChord{0x65});
    CHECK(parse_key("Mouse4") == KeyChord{0x05});
    CHECK(parse_key("PgUp") == KeyChord{0x21});
    CHECK(parse_key("None") == KeyChord{});
}

TEST(keys_parse_rejects_bad_names)
{
    CHECK(!parse_key("").has_value());
    CHECK(!parse_key("F99").has_value());
    CHECK(!parse_key("Shift+").has_value());
    CHECK(!parse_key("Hyper+F6").has_value());
    CHECK(!parse_key("Escape").has_value());
    CHECK(!parse_key("Esc").has_value());
    CHECK(!parse_key("LeftMouse").has_value());
    CHECK(!parse_key("KK").has_value());
}

TEST(keys_names_round_trip)
{
    for (const int key : bindable_keys())
    {
        const KeyChord chord{key, true, true, false};
        const auto back = parse_key(key_name(chord));
        CHECK(back.has_value());
        CHECK(!back || back->key == key);
    }
    CHECK_EQ(key_name(KeyChord{k_f6, true, true, true}), std::string("Ctrl+Shift+Alt+F6"));
    CHECK_EQ(key_name(KeyChord{}), std::string("None"));
    // a modifier key never lists itself as a modifier
    CHECK_EQ(key_name(*parse_key("Alt+LeftAlt")), std::string("LeftAlt"));
}

TEST(keys_defaults_are_the_old_keys)
{
    const KeyBinds binds = KeyBinds::defaults();
    CHECK_EQ(key_name(binds[KeyAction::Host]), std::string("F6"));
    CHECK_EQ(key_name(binds[KeyAction::Join]), std::string("F8"));
    CHECK_EQ(key_name(binds[KeyAction::PlayerList]), std::string("LeftAlt"));
    CHECK_EQ(key_name(binds[KeyAction::WriteState]), std::string("Shift+F6"));
    CHECK_EQ(key_name(binds[KeyAction::Chat]), std::string("Y"));
    for (const auto& info : key_actions())
    {
        CHECK(key_clash(binds, info.action).empty());
    }
}

TEST(keys_clash_with_co_op_and_game_keys)
{
    KeyBinds binds = KeyBinds::defaults();
    binds[KeyAction::Join] = KeyChord{k_f6};
    CHECK_EQ(key_clash(binds, KeyAction::Join), std::string("Host"));
    CHECK_EQ(key_clash(binds, KeyAction::Host), std::string("Join without Steam"));
    binds[KeyAction::Join] = KeyChord{0x74};
    CHECK_EQ(key_clash(binds, KeyAction::Join), std::string("the game's quick save"));
    binds[KeyAction::Join] = KeyChord{0x74, false, true, false}; // F5 fires with Shift held too
    CHECK(!key_clash(binds, KeyAction::Join).empty());
    binds[KeyAction::Join] = KeyChord{'O', true, false, false};
    CHECK_EQ(key_clash(binds, KeyAction::Join), std::string("the UE4SS window"));
    binds[KeyAction::Join] = KeyChord{'O'};
    CHECK(key_clash(binds, KeyAction::Join).empty());
    binds[KeyAction::Join] = KeyChord{'K'};
    CHECK(key_clash(binds, KeyAction::Join).empty());
}

TEST(keys_poller_needs_exact_modifiers)
{
    const KeyBinds binds = KeyBinds::defaults();
    FakeKeys keys;
    KeyPoller poller;
    poller.sync(keys);
    keys.down[k_f6] = true;
    auto pressed = poller.poll(binds, keys);
    CHECK(pressed.size() == 1 && pressed[0] == KeyAction::Host);
    CHECK(poller.poll(binds, keys).empty()); // held, not pressed again
    keys.down[k_f6] = false;
    poller.poll(binds, keys);

    keys.down[k_left_shift] = true;
    keys.down[k_f6] = true;
    pressed = poller.poll(binds, keys);
    CHECK(pressed.size() == 1 && pressed[0] == KeyAction::WriteState);
    keys.down.reset();
    poller.poll(binds, keys);

    keys.down[k_left_ctrl] = true;
    keys.down[k_f8] = true;
    CHECK(poller.poll(binds, keys).empty()); // Ctrl+F8 is not F8
}

TEST(keys_poller_sync_skips_a_key_already_down)
{
    KeyBinds binds = KeyBinds::defaults();
    FakeKeys keys;
    KeyPoller poller;
    poller.sync(keys);
    keys.down['K'] = true;
    binds[KeyAction::Join] = KeyChord{'K'};
    poller.sync(keys);
    CHECK(poller.poll(binds, keys).empty());
    keys.down['K'] = false;
    poller.poll(binds, keys);
    keys.down['K'] = true;
    const auto pressed = poller.poll(binds, keys);
    CHECK(pressed.size() == 1 && pressed[0] == KeyAction::Join);
}

TEST(keys_hold_needs_its_modifiers)
{
    FakeKeys keys;
    CHECK(!chord_held(KeyChord{k_left_alt}, keys));
    keys.down[k_left_alt] = true;
    CHECK(chord_held(KeyChord{k_left_alt}, keys));
    keys.down['U'] = true;
    CHECK(!chord_held(KeyChord{'U', true, false, false}, keys));
    keys.down[k_left_ctrl] = true;
    CHECK(chord_held(KeyChord{'U', true, false, false}, keys));
    CHECK(!chord_held(KeyChord{}, keys));
}

TEST(keys_capture_takes_the_next_key)
{
    FakeKeys keys;
    keys.down[0x0D] = true; // Enter, still down from pressing the row
    KeyCapture capture;
    capture.start(keys);
    CHECK(capture.poll(keys).result == KeyCapture::Result::Waiting);
    keys.down[0x0D] = false;
    CHECK(capture.poll(keys).result == KeyCapture::Result::Waiting);
    keys.down[k_left_shift] = true;
    CHECK(capture.poll(keys).result == KeyCapture::Result::Waiting);
    keys.down[k_f6] = true;
    const auto step = capture.poll(keys);
    CHECK(step.result == KeyCapture::Result::Got);
    CHECK(step.chord == (KeyChord{k_f6, false, true, false}));
}

TEST(keys_capture_takes_a_modifier_on_its_own)
{
    FakeKeys keys;
    KeyCapture capture;
    capture.start(keys);
    keys.down[k_left_alt] = true;
    CHECK(capture.poll(keys).result == KeyCapture::Result::Waiting);
    keys.down[k_left_alt] = false;
    const auto step = capture.poll(keys);
    CHECK(step.result == KeyCapture::Result::Got);
    CHECK(step.chord == KeyChord{k_left_alt});

    capture.start(keys);
    keys.down[k_left_ctrl] = true;
    capture.poll(keys);
    keys.down[k_left_shift] = true;
    capture.poll(keys);
    keys.down[k_left_shift] = false;
    CHECK(capture.poll(keys).result == KeyCapture::Result::Waiting); // two modifiers: not a lone one
}

TEST(keys_capture_escape_cancels)
{
    FakeKeys keys;
    KeyCapture capture;
    capture.start(keys);
    keys.down[k_escape_key] = true;
    CHECK(capture.poll(keys).result == KeyCapture::Result::Cancelled);
}

TEST(keys_config_reads_and_falls_back)
{
    const auto path = fresh_ini("keys");
    Config c = load_or_create_config(path);
    CHECK(c.keys == KeyBinds::defaults());
    CHECK(c.key_warnings.empty());
    CHECK_EQ(ini_string(path, L"Keys", L"WriteState", ""), std::string("Shift+F6"));
    CHECK_EQ(ini_string(path, L"Keys", L"Chat", ""), std::string("Y"));

    ini_write(path, L"Keys", L"Host", "ctrl+k");
    ini_write(path, L"Keys", L"Join", "Banana");
    ini_write(path, L"Keys", L"PlayerList", "None");
    c = load_or_create_config(path);
    CHECK_EQ(key_name(c.keys[KeyAction::Host]), std::string("Ctrl+K"));
    CHECK_EQ(key_name(c.keys[KeyAction::Join]), std::string("F8"));
    CHECK(c.keys[KeyAction::PlayerList].empty());
    CHECK(c.key_warnings.size() == 1);
    CHECK(c.key_warnings.size() == 1 && c.key_warnings[0].find("Join=Banana") != std::string::npos);

    CHECK(save_key(path, KeyAction::Join, KeyChord{'J', false, false, true}));
    CHECK_EQ(key_name(load_or_create_config(path).keys[KeyAction::Join]), std::string("Alt+J"));
}

TEST(keys_old_file_without_keys_gets_the_section)
{
    const auto path = fresh_ini("keys-old");
    std::ofstream(path) << "[Player]\nName=Joel\n[Screen]\nShowHud=on";
    const Config c = load_or_create_config(path);
    CHECK(c.keys == KeyBinds::defaults());
    CHECK(c.key_warnings.empty());
    CHECK_EQ(c.player_name, std::string("Joel"));
    CHECK_EQ(ini_string(path, L"Keys", L"Host", ""), std::string("F6"));
    CHECK_EQ(ini_string(path, L"Screen", L"ShowHud", ""), std::string("on"));
}

TEST(keys_empty_section_is_not_added_twice)
{
    const auto path = fresh_ini("keys-empty");
    std::ofstream(path) << "[Player]\nName=Joel\n[Keys]\n";
    load_or_create_config(path);
    const Config c = load_or_create_config(path);
    CHECK(c.keys == KeyBinds::defaults());
    std::ifstream file(path);
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    CHECK(text.find("[Keys]") == text.rfind("[Keys]"));
    CHECK(text.find("Host=") == std::string::npos);
}
