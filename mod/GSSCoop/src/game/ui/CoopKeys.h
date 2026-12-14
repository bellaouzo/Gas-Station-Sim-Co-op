#pragma once
// The co-op keys in game: polled every tick, rebound from the Co-op keys screen and the Co-op tab, and
// saved to GSSCoop.ini at once. Game thread only.
#include "platform/KeyBinds.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::game
{

class CoopKeys
{
  public:
    CoopKeys(std::filesystem::path ini, const platform::KeyBinds& binds);

    // The press actions since the last tick. Nothing while a rebind waits or the game window lacks focus.
    std::vector<platform::KeyAction> tick(double now);
    const platform::KeyBinds& binds() const { return m_binds; }

    // The next key pressed becomes action's key; Escape cancels.
    void start_capture(platform::KeyAction action, double now);
    void cancel_capture();
    std::optional<platform::KeyAction> capturing() const { return m_capturing; }
    void reset_defaults();
    // What the last rebind did, for the screens.
    const std::string& note() const { return m_note; }
    // Changes whenever the keys, the rebind or the note do.
    std::uint32_t version() const { return m_version; }

  private:
    void set(platform::KeyAction action, const platform::KeyChord& chord);
    void changed(std::string note);

    std::filesystem::path m_ini;
    platform::KeyBinds m_binds;
    platform::KeyPoller m_poller;
    platform::KeyCapture m_capture;
    std::optional<platform::KeyAction> m_capturing;
    double m_capture_until{};
    std::string m_note;
    std::uint32_t m_version{};
};

} // namespace gsscoop::game
