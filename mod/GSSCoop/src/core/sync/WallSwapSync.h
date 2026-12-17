#pragma once
// Walls changed with the hammer (docs/systems/building.md, "Implemented: walls changed with the hammer").
// A wall's place is named by the path of the wall its level put there, which every replacement keeps as its
// OriginalPathName. Each machine watches its own walls; the host's part for a place wins.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/WallMessages.h"
#include "core/sync/EntityTable.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gsscoop::core
{

// A client changed a wall with its hammer; args: WallSwapArgs. The host makes the same change.
inline constexpr ActionId k_action_swap_wall = 133;

struct WallSwapArgs
{
    std::string slot;
    WallLook look;

    static constexpr auto k_fields = std::tuple{&WallSwapArgs::slot, &WallSwapArgs::look};
    bool valid() const { return WallSwapMsg{slot, look}.valid(); }
};

Bytes encode_swap(const WallSwapArgs& args);
std::optional<WallSwapArgs> decode_swap(std::span<const std::uint8_t> data);

// The same class, mesh and materials; paint is left to the wall paint sync.
bool same_part(const WallLook& a, const WallLook& b);

// One wall a scan found on this machine.
struct WallSeen
{
    std::string slot;
    EntityHandle handle{};
    bool changed{}; // bWallTypeEdited: not the part the level put there
    WallLook look;  // without paint
};

class WallSwapSync
{
  public:
    // A wall open in the hammer this long ago still counts as the player's when its part changes.
    static constexpr double k_touch_window = 5.0;
    // The change that follows the mod replacing a wall is the mod's, not the player's.
    static constexpr double k_apply_window = 5.0;
    // Tries at one host part before giving up on it until the host sends another.
    static constexpr int k_max_tries = 3;

    void clear();

    // A hammer here has this wall open.
    void touched(const std::string& slot, double now);
    // The mod is replacing this wall now.
    void applying(const std::string& slot, double now);
    // The walls whose part this machine's player changed since the last scan: a new actor in a place seen
    // before, marked changed, while the hammer had it open. The first scan, and places that appear (a level
    // streaming in), are only remembered.
    std::vector<WallSeen> scan(const std::vector<WallSeen>& seen, double now);

    // Client: the host's part for a place, or this player's own change, which the host takes.
    void on_host(const std::string& slot, const WallLook& look);
    std::optional<WallLook> host_look(const std::string& slot) const;
    // Client: the host's parts that differ from what stands here, leaving out busy places. Each counts as
    // one try.
    std::vector<std::pair<std::string, WallLook>> due(const std::vector<WallSeen>& seen,
                                                      const std::set<std::string>& busy);
    // Client: the host's part for this place was made here. Its materials can read back differently, so the
    // place isn't tried again until the host sends a new part.
    void made(const std::string& slot);
    std::size_t host_count() const { return m_host.size(); }

  private:
    struct Remote
    {
        WallLook look;
        int tries{};
    };

    static bool within(const std::map<std::string, double>& times, const std::string& slot, double now, double window);

    struct Place
    {
        EntityHandle handle{};
        EntityHandle before{}; // its handle on the scan before the newest
        std::uint32_t scan{};  // the newest scan it was in
        bool fresh{};          // that scan was its first
    };

    // Kept from scan to scan, so a scan that finds every wall where it was allocates nothing.
    std::unordered_map<std::string, Place> m_seen;
    std::uint32_t m_scan{};
    bool m_scanned{};
    std::map<std::string, double> m_touched;
    std::map<std::string, double> m_applying;
    std::map<std::string, Remote> m_host;
};

} // namespace gsscoop::core
