#include "CoopKeys.h"

#include "common/Platform.h"
#include "game/engine/Log.h"
#include "platform/Config.h"

#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

using platform::KeyAction;
using platform::KeyChord;

constexpr double k_capture_seconds = 10.0;

bool held_now(int key)
{
    return platform::key_held(key);
}

} // namespace

CoopKeys::CoopKeys(std::filesystem::path ini, const platform::KeyBinds& binds) : m_ini(std::move(ini)), m_binds(binds)
{
    m_poller.sync(held_now);
}

std::vector<KeyAction> CoopKeys::tick(double now)
{
    auto pressed = m_poller.poll(m_binds, held_now);
    const bool focused = platform::own_window_has_focus();
    if (!m_capturing)
    {
        return focused ? pressed : std::vector<KeyAction>{};
    }
    if (now > m_capture_until)
    {
        log_info("keys", "no key pressed for the rebind; nothing changed");
        m_capturing.reset();
        changed("No key was pressed, so nothing changed.");
        return {};
    }
    if (!focused)
    {
        return {};
    }
    const auto step = m_capture.poll(held_now);
    if (step.result == platform::KeyCapture::Result::Cancelled)
    {
        m_capturing.reset();
        changed("Cancelled.");
    }
    else if (step.result == platform::KeyCapture::Result::Got)
    {
        set(*std::exchange(m_capturing, std::nullopt), step.chord);
    }
    return {};
}

void CoopKeys::start_capture(KeyAction action, double now)
{
    m_capture.start(held_now);
    m_capturing = action;
    m_capture_until = now + k_capture_seconds;
    changed(std::format("Press the new key for {}. Esc cancels.", platform::key_action_info(action).label));
}

void CoopKeys::cancel_capture()
{
    if (m_capturing)
    {
        m_capturing.reset();
        changed("Cancelled.");
    }
}

void CoopKeys::reset_defaults()
{
    m_capturing.reset();
    const auto defaults = platform::KeyBinds::defaults();
    bool saved = true;
    for (const auto& info : platform::key_actions())
    {
        saved = platform::save_key(m_ini, info.action, defaults[info.action]) && saved;
    }
    m_binds = defaults;
    if (!saved)
    {
        log_warn("keys", "could not save the keys to GSSCoop.ini; they last until the game closes");
    }
    m_poller.sync(held_now);
    log_info("keys", "keys back to the defaults: " + platform::key_summary(m_binds));
    changed("Keys back to the defaults.");
}

void CoopKeys::set(KeyAction action, const KeyChord& chord)
{
    const auto& info = platform::key_action_info(action);
    const std::string name = platform::key_name(chord);
    m_binds[action] = chord;
    m_poller.sync(held_now);
    if (!platform::save_key(m_ini, action, chord))
    {
        log_warn("keys", std::format("could not save {} to GSSCoop.ini; it lasts until the game closes", name));
    }
    const std::string clash = platform::key_clash(m_binds, action);
    log_info("keys",
             std::format("{} is now {}{}", info.label, name, clash.empty() ? "" : " (also used by " + clash + ")"));
    changed(std::format("{} is now {}.", info.label, name) +
            (clash.empty() ? std::string() : " " + platform::key_name(chord) + " is also used by " + clash + "."));
}

void CoopKeys::changed(std::string note)
{
    m_note = std::move(note);
    ++m_version;
}

} // namespace gsscoop::game
