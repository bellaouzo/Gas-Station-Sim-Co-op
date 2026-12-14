#pragma once
// Where the in-game update stands, and how the main menu and the Co-op tab say it.
#include <optional>
#include <string>

namespace gsscoop::core
{

struct UpdateStatus
{
    enum class Phase
    {
        Off, // AutoUpdate=off, or no place to keep downloads
        Checking,
        UpToDate,
        CheckFailed,
        Available,
        Downloading,
        Installing,
        Installed, // waits for a restart
        Failed,    // the install did not happen; the old files are still in place
    };

    Phase phase{Phase::Off};
    std::string current;           // the running version
    bool release_build{};          // installed from a release zip, not a dev build
    std::string latest;            // the newer version, from Available on
    std::string page;              // its release page
    std::string problem;           // Available: why it can't be installed from the game
    std::optional<float> progress; // Downloading: 0 to 1
    std::string detail;            // CheckFailed and Failed: why; Installed: where the old files went

    // Available and nothing stops the install, or a failed install that may work on another try.
    bool can_install() const { return (phase == Phase::Available || phase == Phase::Failed) && problem.empty(); }
};

// One line for the main menu; empty when there is nothing to say there.
std::string update_menu_text(const UpdateStatus& s);
// The main menu button, empty while it should be hidden.
std::string update_button_text(const UpdateStatus& s);
// The line in the Co-op tab, which also says when there is nothing new.
std::string update_panel_text(const UpdateStatus& s);
// The running version as the Co-op tab shows it: "0.5.0-beta" or "0.5.0-beta (dev build)".
std::string version_label(const UpdateStatus& s);
// The menus' corner label and the player list's footer: "GSSCoop 0.5.0-beta (dev build)", and with with_update a
// note while an update is on offer or waits for a restart. Before the updater has reported, k_mod_version alone.
std::string version_line(const UpdateStatus& s, bool with_update);
// Problems are shown as warnings, the rest as plain information.
bool update_text_is_warning(const UpdateStatus& s);

} // namespace gsscoop::core
