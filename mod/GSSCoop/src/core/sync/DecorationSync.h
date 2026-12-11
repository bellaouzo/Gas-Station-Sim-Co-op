#pragma once
// Owned decorations shown or hidden (docs/systems/building.md, "Implemented: hidden decorations"). The host's
// AGSSGameState.DecorationsHidden is the shared one; a client reports what its own player toggled.
#include "core/protocol/ActionMessages.h"

#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// A client's player hid or showed an owned decoration in its own game. Args: encode_toggle_arg.
inline constexpr ActionId k_action_decoration_shown = 72;

struct DecorationToggle
{
    std::string map;
    bool hidden{};

    bool operator==(const DecorationToggle&) const = default;
};

Bytes encode_toggle_arg(const DecorationToggle& toggle);
// A name that isn't empty, a 0 or 1, nothing after it.
std::optional<DecorationToggle> decode_toggle_arg(std::span<const std::uint8_t> data);

// Sorted, without empty names or duplicates, at most k_max_hidden_decorations long.
std::vector<std::string> normalize_hidden(std::vector<std::string> names);

// What turns the list local into target (both normalized): hide what only target has, show what only local
// has. Names in skip are left out.
std::vector<DecorationToggle> hidden_changes(std::span<const std::string> target, std::span<const std::string> local,
                                             const std::set<std::string>& skip = {});

// Client: the host's list, this game's last reading, and the toggles asked for.
class HiddenFollower
{
  public:
    void on_host(std::vector<std::string> hidden);
    const std::optional<std::vector<std::string>>& host() const { return m_host; }

    // This game's list as read now; the first reading is the baseline. Returns what this game's player
    // toggled since the last reading and the host doesn't have yet, each one once until it is answered.
    std::vector<DecorationToggle> local(std::vector<std::string> hidden);
    // The reading after the mod itself changed this game's list, so it isn't taken for the player's toggle.
    void rebase(std::vector<std::string> hidden) { m_last = normalize_hidden(std::move(hidden)); }
    // An accepted toggle is now in the host's list; any other answer puts this game back like the host's.
    void answered(const DecorationToggle& toggle, bool accepted);
    bool asking(const std::string& map) const { return m_asking.contains(map); }

    // Once after each host list or refusal: what to call so this game's list matches the host's. Maps
    // being asked for are left alone.
    std::vector<DecorationToggle> take_due(const std::vector<std::string>& hidden);
    void clear();

  private:
    std::optional<std::vector<std::string>> m_host;
    std::optional<std::vector<std::string>> m_last;
    std::set<std::string> m_asking;
    bool m_due{};
};

} // namespace gsscoop::core
