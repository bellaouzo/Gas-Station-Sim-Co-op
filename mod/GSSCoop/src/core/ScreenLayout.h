#pragma once
// Rectangles on the HUD, in 1080p screen units, and keeping our tags clear of the game's own widgets.
#include <span>
#include <vector>

namespace gsscoop::core
{

struct Point
{
    float x{}, y{};
};

struct Rect
{
    float x{}, y{}, w{}, h{};

    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool overlaps(const Rect& o) const { return x < o.right() && o.x < right() && y < o.bottom() && o.y < bottom(); }
};

// The game's HUD widgets (GSS_PlayerOverlay_WBP and the side notifications), with a margin. The widgets
// draw over the canvas, so whatever we put there is hidden. Below 1080p the game scales its widgets down
// further than the overlay does, so these stay on the safe side.
std::vector<Rect> game_hud_rects(Point screen);

enum class Slide
{
    Horizontal,
    Vertical,
};

// r moved the least distance along `first` that leaves it overlapping none of keep_out and inside bounds,
// or failing that along the other axis. Unchanged when it is already clear or nothing fits.
Rect clear_of(const Rect& r, std::span<const Rect> keep_out, const Rect& bounds, Slide first);

} // namespace gsscoop::core
