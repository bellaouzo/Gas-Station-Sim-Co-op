#pragma once
// Wall paint (docs/systems/maintenance.md, "Implemented: wall paint"). A repaint is sent once, when it is
// finished; wear is never sent. Every machine watches its own walls the same way: the host broadcasts
// its finished repaints, a client reports its own.
#include "core/protocol/WallMessages.h"
#include "core/Types.h"

#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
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

// Colour, colour type and wallpaper; durability left out.
bool same_look(const WallPaint& a, const WallPaint& b);
// A new look, or durability that went up. Wear only takes durability away.
bool repainted(const WallPaint& before, const WallPaint& after);
// Whether another machine's paint should go on a side that shows local: a different look, or a fresh
// coat over worn paint. A durability gap from wear alone never counts.
bool worth_applying(const WallPaint& local, const WallPaint& remote);

class WallPaintSync
{
  public:
    // A repaint is finished once its paint has not changed for this long, or has reached full durability.
    static constexpr double k_settle = 1.5;

    void clear();

    // The sides this machine's game repainted that are now finished. painting holds the walls whose
    // paint minigame is open here; they are only finished at full durability. The first look at a side
    // and any wear are only remembered.
    std::vector<std::pair<WallSideKey, WallPaint>> finished(const WallSides& local, double now,
                                                            const std::set<NetId>& painting);
    // A repaint here that is still going on.
    bool pending(WallSideKey key) const;
    // The game shows this now, after the mod applied another machine's paint.
    void seen(WallSideKey key, const WallPaint& paint);

    // Client: the host's paint for a side, or the client's own finished repaint, which the host takes.
    void on_host(WallSideKey key, const WallPaint& paint, double now);
    std::optional<WallPaint> host_paint(WallSideKey key) const;
    // Client: the host's paint when the local look has differed from it for grace seconds, counted from
    // the last host paint. Never while the side is painted here. The wait starts again after a return.
    std::optional<WallPaint> drift(WallSideKey key, const WallPaint& local, double now, double grace, bool painting);

  private:
    struct Seen
    {
        WallPaint paint;
        std::optional<double> changed_at; // a repaint not finished yet
    };
    struct Remote
    {
        WallPaint paint;
        double quiet_from{};
        std::optional<double> differs_from;
    };

    std::map<WallSideKey, Seen> m_seen;
    std::map<WallSideKey, Remote> m_host;
};

} // namespace gsscoop::core
