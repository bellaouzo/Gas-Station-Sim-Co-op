#pragma once
// Wall paint (docs/systems/maintenance.md, "Implemented: wall paint"). The host owns every wall side's
// colour and durability; a client reports its player's repaints and keeps its walls at the host's values.
#include "core/protocol/WallMessages.h"
#include "core/Types.h"

#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace gsscoop::core
{

struct WallSideKey
{
    NetId wall{k_no_entity};
    std::uint8_t side{};

    auto operator<=>(const WallSideKey&) const = default;
};

using WallSides = std::map<WallSideKey, WallPaint>;

bool same_paint(const WallPaint& a, const WallPaint& b);
// A new colour, colour type or wallpaper, or durability that went up. Wear only takes durability away.
bool repainted(const WallPaint& before, const WallPaint& after);

class WallPaintSync
{
  public:
    void clear();

    // Host: the sides whose paint is not the one last sent, which now count as sent.
    std::vector<std::pair<WallSideKey, WallPaint>> changed(const WallSides& sides);
    void resend(WallSideKey key) { m_sent.erase(key); }

    // Client: the host's paint arrived.
    void on_host(WallSideKey key, const WallPaint& paint, double now);
    std::optional<WallPaint> host_paint(WallSideKey key) const;
    // Client: false while this player's own repaint of the side is newer than grace seconds, so the
    // host's older answer doesn't undo a painting still going on.
    bool settled(WallSideKey key, double now, double grace) const;
    // Client: the sides this player repainted since the last call. Each counts as reported. The first
    // look at a side and any wear are only remembered.
    std::vector<std::pair<WallSideKey, WallPaint>> painted(const WallSides& local, double now);
    // Client: the game shows this now, after the mod applied the host's paint.
    void seen(WallSideKey key, const WallPaint& paint) { m_seen[key] = paint; }
    // Client: the host's paint when the local one has differed from it for grace seconds, counted from
    // the last host paint or report. The wait starts again after it is returned.
    std::optional<WallPaint> drift(WallSideKey key, const WallPaint& local, double now, double grace);

  private:
    struct Remote
    {
        WallPaint paint;
        double quiet_from{};
        std::optional<double> differs_from;
    };

    WallSides m_sent;
    std::map<WallSideKey, Remote> m_host;
    WallSides m_seen;
    std::map<WallSideKey, double> m_reported_at;
};

} // namespace gsscoop::core
