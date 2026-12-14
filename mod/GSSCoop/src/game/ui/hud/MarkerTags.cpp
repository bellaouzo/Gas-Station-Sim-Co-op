#include "MarkerTags.h"

#include "HudCanvas.h"
#include "ScreenEdge.h"

#include <algorithm>
#include <format>
#include <span>
#include <string>

namespace gsscoop::game
{
namespace
{

constexpr float k_pin = 8.f;         // half the diamond's height
constexpr float k_pop_time = 0.25f;  // a new pin shrinks to its size over this
constexpr float k_pulse_time = 0.8f; // and sends a ring out over this
constexpr float k_stem = 10.f;       // between the pin and its box
constexpr float k_label_row = 24.f;
constexpr float k_info_row = 22.f;
constexpr float k_edge_alpha = 0.9f;

std::string name_of(const std::vector<core::PlayerView>& players, core::PlayerId id)
{
    const auto it = std::ranges::find(players, id, &core::PlayerView::id);
    return it != players.end() ? it->name : std::format("Player {}", id);
}

void diamond(HudCanvas& canvas, Point c, float r, Color color, float thickness)
{
    const Point top{c.x, c.y - r}, right{c.x + r, c.y}, bottom{c.x, c.y + r}, left{c.x - r, c.y};
    canvas.line(top, right, color, thickness);
    canvas.line(right, bottom, color, thickness);
    canvas.line(bottom, left, color, thickness);
    canvas.line(left, top, color, thickness);
}

void draw_pin(HudCanvas& canvas, const MarkerTag& m, const std::string& name, Point p, float dist,
              std::span<const Rect> hud, Point screen)
{
    const float a = m.alpha;
    const Color own = player_color(m.id);
    if (m.age < k_pulse_time)
    {
        const float t = m.age / k_pulse_time;
        diamond(canvas, p, k_pin * (1.f + 2.f * t), faded(own, a * (1.f - t)), 2.f);
    }
    const float r = k_pin * (1.f + 0.6f * (1.f - ease_out_cubic(m.age / k_pop_time)));
    diamond(canvas, p, r + 1.5f, faded(k_ink, a * 0.8f), 5.f);
    diamond(canvas, p, r, faded(own, a), 3.f);
    canvas.rect(p.x - 2, p.y - 2, 4, 4, faded(own, a));

    // Text sizes stay fixed while the pin pops: each new size makes the engine draw its glyphs again.
    const std::string range = dist >= 0 ? distance_text(dist) : std::string{};
    const float label_w = m.label.empty() ? 0.f : canvas.measure(m.label, 16).w;
    const float name_w = canvas.measure(name, 13).w;
    const float range_w = range.empty() ? 0.f : 6 + canvas.measure(range, 13).w;
    const float w = 12 + std::max(label_w, name_w + range_w) + 10;
    const float h = (m.label.empty() ? 0.f : k_label_row) + k_info_row;
    const Rect box = clear_of_hud(Rect{p.x - w / 2, p.y - k_pin - k_stem - h, w, h}, hud, screen);
    canvas.rect(p.x - 1, p.y - k_pin - k_stem, 2, k_stem, faded(own, a));
    canvas.rect(box, faded(k_panel_tag, a));
    canvas.rect(box.x, box.y, 2, h, faded(own, a));
    float y = box.y;
    if (!m.label.empty())
    {
        canvas.text_in_row(m.label, box.x + 12, y, k_label_row, faded(k_text, a), 16);
        y += k_label_row;
    }
    canvas.text_in_row(name, box.x + 12, y, k_info_row, faded(k_text_2, a), 13);
    if (!range.empty())
    {
        canvas.text_in_row(range, box.x + 12 + name_w + 6, y, k_info_row, faded(k_text_3, a), 13);
    }
}

void draw_edge(HudCanvas& canvas, const MarkerTag& m, const std::string& name, Point dir, float dist, const Rect& safe,
               std::span<const Rect> hud)
{
    const float a = m.alpha * k_edge_alpha;
    const std::string& main = m.label.empty() ? name : m.label;
    std::string extra = m.label.empty() ? std::string() : name;
    if (dist >= 0)
    {
        extra += (extra.empty() ? "" : "  ") + distance_text(dist);
    }
    const float main_w = canvas.measure(main, 14).w;
    const float extra_w = extra.empty() ? 0.f : 6 + canvas.measure(extra, 13).w;
    const float h = 26, w = 26 + main_w + extra_w + 10;
    const EdgeChip at = edge_chip(dir, w, h, safe, hud);
    const Rect& chip = at.chip;
    const Color own = faded(player_color(m.id), a);
    canvas.rect(chip, faded(k_panel_tag, a));
    canvas.rect(chip.x, chip.y, 2, h, own);
    diamond(canvas, {chip.x + 16, chip.y + h / 2}, 4.f, own, 2.f);
    canvas.text_in_row(main, chip.x + 26, chip.y, h, faded(k_text, a), 14);
    if (!extra.empty())
    {
        canvas.text_in_row(extra, chip.x + 26 + main_w + 6, chip.y, h, faded(k_text_3, a), 13);
    }
    draw_chevron(canvas, at, own);
}

} // namespace

void draw_marker_tags(HudCanvas& canvas, const std::vector<MarkerTag>& markers,
                      const std::vector<core::PlayerView>& players, Point screen)
{
    if (markers.empty())
    {
        return;
    }
    const auto view = view_axes(canvas, screen);
    const Rect safe = hud_safe_area(screen);
    const auto hud = core::game_hud_rects(screen);
    for (const MarkerTag& m : markers)
    {
        const core::Vec3 at{m.x, m.y, m.z};
        const float dist = distance_m(view, at);
        const std::string name = name_of(players, m.id);
        const auto p = canvas.project(at);
        if (p && inside(safe, *p))
        {
            draw_pin(canvas, m, name, *p, dist, hud, screen);
        }
        else if (const auto dir = edge_direction(p, view, at, screen))
        {
            draw_edge(canvas, m, name, *dir, dist, safe, hud);
        }
    }
}

} // namespace gsscoop::game
