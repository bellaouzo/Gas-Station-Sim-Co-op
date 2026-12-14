#include "ScreenLayout.h"

#include <cmath>
#include <limits>
#include <optional>

namespace gsscoop::core
{
namespace
{

constexpr float k_margin = 8.f;
constexpr float k_gap = 4.f;
constexpr float k_slack = 0.01f;

Rect padded(float x, float y, float w, float h)
{
    return {x - k_margin, y - k_margin, w + 2 * k_margin, h + 2 * k_margin};
}

bool clear(const Rect& r, std::span<const Rect> keep_out)
{
    for (const Rect& k : keep_out)
    {
        if (r.overlaps(k))
        {
            return false;
        }
    }
    return true;
}

bool within(const Rect& r, const Rect& b)
{
    return r.x >= b.x - k_slack && r.y >= b.y - k_slack && r.right() <= b.right() + k_slack &&
           r.bottom() <= b.bottom() + k_slack;
}

std::optional<Rect> slide(const Rect& r, std::span<const Rect> keep_out, const Rect& bounds, Slide axis)
{
    const bool across = axis == Slide::Horizontal;
    const float from = across ? r.x : r.y;
    const float size = across ? r.w : r.h;
    std::vector<float> tries{across ? bounds.x : bounds.y, (across ? bounds.right() : bounds.bottom()) - size};
    for (const Rect& k : keep_out)
    {
        tries.push_back((across ? k.x : k.y) - size - k_gap);
        tries.push_back((across ? k.right() : k.bottom()) + k_gap);
    }
    std::optional<Rect> best;
    float best_move = std::numeric_limits<float>::max();
    for (const float at : tries)
    {
        Rect moved = r;
        (across ? moved.x : moved.y) = at;
        const float move = std::abs(at - from);
        if (move < best_move && within(moved, bounds) && clear(moved, keep_out))
        {
            best = moved;
            best_move = move;
        }
    }
    return best;
}

} // namespace

std::vector<Rect> game_hud_rects(Point screen)
{
    const float mid = screen.y / 2;
    return {
        padded(20, 24, 494, 84),                     // money, popularity level, airplanes
        padded(20, 90, 230, 156),                    // dirt meter, traffic meter
        padded(screen.x - 228, 24, 206, 86),         // clock
        padded(screen.x - 330, mid - 260, 310, 520), // tasks and challenges
        padded(20, mid - 120, 210, 300),             // side notifications
        padded(28, screen.y - 136, 226, 126),        // key hints
    };
}

Rect clear_of(const Rect& r, std::span<const Rect> keep_out, const Rect& bounds, Slide first)
{
    if (clear(r, keep_out))
    {
        return r;
    }
    const Slide second = first == Slide::Horizontal ? Slide::Vertical : Slide::Horizontal;
    if (const auto moved = slide(r, keep_out, bounds, first))
    {
        return *moved;
    }
    return slide(r, keep_out, bounds, second).value_or(r);
}

} // namespace gsscoop::core
