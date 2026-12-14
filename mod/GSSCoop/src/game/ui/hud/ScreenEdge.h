#pragma once
// Pointing at things in the world from the HUD: distances from the camera, and chips with a chevron on the
// edge of the screen for what is out of view. Used by name tags and markers.
#include "core/Types.h"
#include "HudStyle.h"

#include <optional>
#include <string>

namespace gsscoop::game
{

class HudCanvas;

struct ViewAxes
{
    core::Vec3 pos, right, up;
};

// The HUD has no camera accessor, but deprojecting the centre and two edges gives the view axes.
std::optional<ViewAxes> view_axes(HudCanvas& canvas, Point screen);

// Metres from the camera; negative when the camera is unknown.
float distance_m(const std::optional<ViewAxes>& view, core::Vec3 at);
std::string distance_text(float metres);

// Where on-screen tags may go; the rest point from the edge.
Rect hud_safe_area(Point screen);
bool inside(const Rect& r, Point p);

// The way from the screen centre to a point out of view: towards its projection, or for a point behind
// the camera from the view axes. nullopt without either.
std::optional<Point> edge_direction(std::optional<Point> projected, const std::optional<ViewAxes>& view, core::Vec3 at,
                                    Point screen);

enum class Edge
{
    Left,
    Right,
    Top,
    Bottom,
};

struct EdgeChip
{
    Rect chip;
    Edge edge;
};

// A w by h chip on the edge of safe where a ray from its centre along dir leaves it, with room for the
// chevron outside it.
EdgeChip edge_chip(Point dir, float w, float h, const Rect& safe);
void draw_chevron(HudCanvas& canvas, const EdgeChip& at, Color c);

} // namespace gsscoop::game
