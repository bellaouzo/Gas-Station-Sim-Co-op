#include "ScreenEdge.h"

#include "HudCanvas.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace gsscoop::game
{
namespace
{

using core::Vec3;

constexpr float k_chevron_room = 13.f; // chevron (7) plus its gap to the chip (6)

Vec3 sub(Vec3 a, Vec3 b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

float dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 unit(Vec3 v)
{
    const float n = std::sqrt(dot(v, v));
    return n > 1e-6f ? Vec3{v.x / n, v.y / n, v.z / n} : Vec3{};
}

Point unit(Point p)
{
    const float n = std::hypot(p.x, p.y);
    return n > 1e-4f ? Point{p.x / n, p.y / n} : Point{0, 1};
}

} // namespace

std::optional<ViewAxes> view_axes(HudCanvas& canvas, Point screen)
{
    const auto centre = canvas.deproject({screen.x / 2, screen.y / 2});
    const auto right = canvas.deproject({screen.x, screen.y / 2});
    const auto up = canvas.deproject({screen.x / 2, 0});
    if (!centre || !right || !up)
    {
        return std::nullopt;
    }
    const Vec3 f = unit(centre->dir);
    const auto axis = [&](Vec3 d) {
        const float along = dot(d, f);
        return unit(sub(d, {f.x * along, f.y * along, f.z * along}));
    };
    return ViewAxes{centre->origin, axis(right->dir), axis(up->dir)};
}

float distance_m(const std::optional<ViewAxes>& view, Vec3 at)
{
    if (!view)
    {
        return -1.f;
    }
    const Vec3 rel = sub(at, view->pos);
    return std::sqrt(dot(rel, rel)) / 100;
}

std::string distance_text(float metres)
{
    return std::format("{} m", std::lround(metres));
}

Rect hud_safe_area(Point screen)
{
    return Rect{48, 96, screen.x - 96, screen.y - 168};
}

bool inside(const Rect& r, Point p)
{
    return p.x >= r.x && p.x <= r.right() && p.y >= r.y && p.y <= r.bottom();
}

Rect clear_of_hud(const Rect& box, std::span<const Rect> hud, Point screen)
{
    return core::clear_of(box, hud, Rect{0, 0, screen.x, screen.y}, core::Slide::Horizontal);
}

std::optional<Point> edge_direction(std::optional<Point> projected, const std::optional<ViewAxes>& view, Vec3 at,
                                    Point screen)
{
    if (projected)
    {
        return unit(Point{projected->x - screen.x / 2, projected->y - screen.y / 2});
    }
    if (!view)
    {
        return std::nullopt;
    }
    const Vec3 rel = sub(at, view->pos);
    Point dir = unit(Point{dot(rel, view->right), -dot(rel, view->up)});
    dir.y = std::max(dir.y, 0.35f); // behind you reads as below, not above
    return unit(dir);
}

EdgeChip edge_chip(Point dir, float w, float h, const Rect& safe, std::span<const Rect> hud)
{
    const Point c{safe.x + safe.w / 2, safe.y + safe.h / 2};
    constexpr float none = std::numeric_limits<float>::max();
    const float tx = dir.x > 0 ? (safe.right() - c.x) / dir.x : dir.x < 0 ? (safe.x - c.x) / dir.x : none;
    const float ty = dir.y > 0 ? (safe.bottom() - c.y) / dir.y : dir.y < 0 ? (safe.y - c.y) / dir.y : none;
    const Edge edge = tx < ty ? (dir.x > 0 ? Edge::Right : Edge::Left) : (dir.y > 0 ? Edge::Bottom : Edge::Top);
    const float t = std::min(tx, ty);
    const Point hit{c.x + dir.x * t, c.y + dir.y * t};

    Rect inner = safe;
    inner.x += edge == Edge::Left ? k_chevron_room : 0;
    inner.y += edge == Edge::Top ? k_chevron_room : 0;
    inner.w -= edge == Edge::Left || edge == Edge::Right ? k_chevron_room : 0;
    inner.h -= edge == Edge::Top || edge == Edge::Bottom ? k_chevron_room : 0;
    const Rect chip{std::max(inner.x, std::min(hit.x - w / 2, inner.right() - w)),
                    std::max(inner.y, std::min(hit.y - h / 2, inner.bottom() - h)), w, h};

    // The chevron is part of what has to stay clear.
    const float room_x = edge == Edge::Left ? k_chevron_room : 0, room_y = edge == Edge::Top ? k_chevron_room : 0;
    const bool side = edge == Edge::Left || edge == Edge::Right;
    const Rect with_chevron{chip.x - room_x, chip.y - room_y, w + (side ? k_chevron_room : 0),
                            h + (side ? 0 : k_chevron_room)};
    const Rect moved = core::clear_of(with_chevron, hud, safe, side ? core::Slide::Vertical : core::Slide::Horizontal);
    return {Rect{moved.x + room_x, moved.y + room_y, w, h}, edge};
}

void draw_chevron(HudCanvas& canvas, const EdgeChip& at, Color c)
{
    const Rect& chip = at.chip;
    const float cx = chip.x + chip.w / 2, cy = chip.y + chip.h / 2;
    Point tip, arm1, arm2;
    switch (at.edge)
    {
    case Edge::Left:
        tip = {chip.x - k_chevron_room, cy}, arm1 = {tip.x + 7, cy - 7}, arm2 = {tip.x + 7, cy + 7};
        break;
    case Edge::Right:
        tip = {chip.right() + k_chevron_room, cy}, arm1 = {tip.x - 7, cy - 7}, arm2 = {tip.x - 7, cy + 7};
        break;
    case Edge::Top:
        tip = {cx, chip.y - k_chevron_room}, arm1 = {cx - 7, tip.y + 7}, arm2 = {cx + 7, tip.y + 7};
        break;
    case Edge::Bottom:
        tip = {cx, chip.bottom() + k_chevron_room}, arm1 = {cx - 7, tip.y - 7}, arm2 = {cx + 7, tip.y - 7};
        break;
    }
    canvas.line(arm1, tip, c, 2.5f);
    canvas.line(tip, arm2, c, 2.5f);
}

} // namespace gsscoop::game
