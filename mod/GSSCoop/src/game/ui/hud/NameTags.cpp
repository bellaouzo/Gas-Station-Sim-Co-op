#include "NameTags.h"

#include "HudCanvas.h"
#include "HudIcons.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <map>
#include <string>

namespace gsscoop::game
{
namespace
{

using core::Vec3;

constexpr float k_marker_alpha = 0.9f;
constexpr float k_chevron_room = 13.f;   // chevron (7) plus its gap to the chip (6)
constexpr float k_activity_range = 20.f; // metres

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

struct Camera
{
    Vec3 pos, right, up;
};

// The HUD has no camera accessor, but deprojecting the centre and two edges gives the view axes.
std::optional<Camera> camera(HudCanvas& canvas, Point screen)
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
    return Camera{centre->origin, axis(right->dir), axis(up->dir)};
}

// Two sizes, not a smooth shrink: the engine draws the glyphs of every new text size again, which
// stalled a frame for 30 ms or more each time a player walked through one.
constexpr float k_small_scale = 0.75f;
constexpr float k_small_beyond = 22.f;
constexpr float k_full_within = 18.f;

float tag_scale(core::PlayerId id, float d)
{
    static std::map<core::PlayerId, bool> small;
    bool& is_small = small[id];
    is_small = is_small ? d > k_full_within : d > k_small_beyond;
    return is_small ? k_small_scale : 1.f;
}

float tag_alpha(float d)
{
    if (d < 1.5f)
    {
        return 0.35f; // someone right in front of you shouldn't hide them
    }
    if (d < 3)
    {
        return 0.35f + 0.65f * (d - 1.5f) / 1.5f;
    }
    return d < 25 ? 1.f : d < 35 ? 1.f - 0.15f * (d - 25) / 10 : 0.85f;
}

std::string distance_text(float d)
{
    return std::format("{} m", std::lround(d));
}

struct Tag
{
    const NameTag* source{};
    Point anchor;
    float dist{}; // metres; negative when the camera is unknown
    std::optional<int> ping;
    Rect box;
    float scale{1.f};

    float s() const { return scale; }
    bool host() const { return source->id == core::k_host_player; }
    bool lag() const { return ping && *ping >= 150; }
    bool far() const { return dist > 10; }
    // what the player is doing at a register or pump, for whoever stands close enough to watch
    bool busy() const { return !source->activity.empty() && dist < k_activity_range; }
    float row() const { return 30 * s(); }
};

float tag_width(HudCanvas& canvas, const Tag& t)
{
    const float s = t.s();
    float w = canvas.measure(t.source->name, 18 * s).w;
    w += t.host() ? 15 * s + 6 * s : 0;
    w += t.lag() ? 13 * s + 6 * s : 0;
    w += t.far() ? canvas.measure(distance_text(t.dist), 14 * s).w + 6 * s : 0;
    if (t.busy())
    {
        w = std::max(w, canvas.measure(t.source->activity, 14 * s).w);
    }
    return 10 * s + w + 10 * s;
}

void draw_tag(HudCanvas& canvas, const HudIcons& icons, const Tag& t)
{
    const float s = t.s(), a = tag_alpha(t.dist < 0 ? 5.f : t.dist), row = t.row();
    const Color own = player_color(t.source->id);
    const Rect& b = t.box;
    canvas.rect(t.anchor.x - s, t.anchor.y - 6 * s, 2 * s, 6 * s, faded(own, a));
    canvas.rect(b, faded(k_panel_tag, a));
    const float line = std::max(1.f, 2 * s);
    canvas.rect(b.x, b.bottom() - line, b.w, line, faded(own, a));
    float x = b.x + 10 * s;
    if (t.host())
    {
        canvas.texture(icons.host(canvas.ui()), x, b.y + (row - 15 * s) / 2, 15 * s, faded(k_orange, a));
        x += 21 * s;
    }
    canvas.text_in_row(t.source->name, x, b.y, row, faded(k_text, a), 18 * s);
    x += canvas.measure(t.source->name, 18 * s).w + 6 * s;
    if (t.lag())
    {
        const auto quality = ping_quality(*t.ping);
        const float bottom = b.y + row / 2 + 5.5f * s;
        for (int i = 0; i < 3; ++i)
        {
            const float h = (5.f + 3.f * static_cast<float>(i)) * s;
            const Color c = i < quality.bars ? quality.color : k_unlit_tag;
            canvas.rect(x + 5 * s * static_cast<float>(i), bottom - h, 3 * s, h, faded(c, a));
        }
        x += 19 * s;
    }
    if (t.far())
    {
        canvas.text_in_row(distance_text(t.dist), x, b.y, row, faded(k_text_3, a), 14 * s);
    }
    if (t.busy())
    {
        canvas.text_in_row(t.source->activity, b.x + 10 * s, b.y + row - 4 * s, b.h - row, faded(k_text_3, a), 14 * s);
    }
}

// Nearest first, each pushed up clear of the ones before it.
void place_tags(HudCanvas& canvas, std::vector<Tag>& tags)
{
    std::sort(tags.begin(), tags.end(), [](const Tag& x, const Tag& y) { return x.dist < y.dist; });
    for (std::size_t i = 0; i < tags.size(); ++i)
    {
        Tag& t = tags[i];
        const float s = t.s(), w = tag_width(canvas, t), h = t.row() + (t.busy() ? 20 * s : 0);
        t.box = Rect{t.anchor.x - w / 2, t.anchor.y - 6 * s - h, w, h};
        for (int pass = 0; pass < 3; ++pass)
        {
            for (std::size_t j = 0; j < i; ++j)
            {
                if (t.box.overlaps(tags[j].box))
                {
                    t.box.y = tags[j].box.y - h - 4;
                }
            }
        }
    }
}

enum class Edge
{
    Left,
    Right,
    Top,
    Bottom,
};

void draw_chevron(HudCanvas& canvas, const Rect& chip, Edge edge, Color c)
{
    const float cx = chip.x + chip.w / 2, cy = chip.y + chip.h / 2;
    Point tip, arm1, arm2;
    switch (edge)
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

// A chip on the edge of the safe area, where a ray from its centre along dir leaves it.
void draw_marker(HudCanvas& canvas, const NameTag& tag, Point dir, float dist, const Rect& safe)
{
    const std::string range = dist >= 0 ? distance_text(dist) : std::string{};
    const float name_w = canvas.measure(tag.name, 14).w;
    const float w = 12 + name_w + (range.empty() ? 0 : 6 + canvas.measure(range, 13).w) + 10, h = 26;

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

    const Color own = faded(player_color(tag.id), k_marker_alpha);
    canvas.rect(chip, faded(k_panel_tag, k_marker_alpha));
    canvas.rect(chip.x, chip.y, 2, h, own);
    canvas.text_in_row(tag.name, chip.x + 12, chip.y, h, faded(k_text, k_marker_alpha), 14);
    if (!range.empty())
    {
        canvas.text_in_row(range, chip.x + 12 + name_w + 6, chip.y, h, faded(k_text_3, k_marker_alpha), 13);
    }
    draw_chevron(canvas, chip, edge, own);
}

std::optional<int> ping_of(const std::vector<core::PlayerView>& players, core::PlayerId id)
{
    const auto it = std::find_if(players.begin(), players.end(), [&](const auto& p) { return p.id == id; });
    return it != players.end() ? it->ping_ms : std::nullopt;
}

} // namespace

void draw_name_tags(HudCanvas& canvas, const HudIcons& icons, const std::vector<NameTag>& tags,
                    const std::vector<core::PlayerView>& players, Point screen, std::optional<Rect> avoid)
{
    if (tags.empty())
    {
        return;
    }
    const auto cam = camera(canvas, screen);
    const Rect safe{48, 96, screen.x - 96, screen.y - 168};
    std::vector<Tag> shown;
    struct Offscreen
    {
        const NameTag* tag;
        Point dir;
        float dist;
    };
    std::vector<Offscreen> markers;
    for (const auto& tag : tags)
    {
        const Vec3 head{tag.x, tag.y, tag.z};
        const Vec3 rel = cam ? sub(head, cam->pos) : Vec3{};
        const float dist = cam ? std::sqrt(dot(rel, rel)) / 100 : -1.f;
        const auto p = canvas.project(head);
        if (p && p->x >= safe.x && p->x <= safe.right() && p->y >= safe.y && p->y <= safe.bottom())
        {
            Tag shown_tag{&tag, *p, dist, ping_of(players, tag.id)};
            shown_tag.scale = tag_scale(tag.id, std::max(dist, 0.f));
            shown.push_back(std::move(shown_tag));
        }
        else if (p)
        {
            markers.push_back({&tag, unit(Point{p->x - screen.x / 2, p->y - screen.y / 2}), dist});
        }
        else if (cam)
        {
            Point dir = unit(Point{dot(rel, cam->right), -dot(rel, cam->up)});
            dir.y = std::max(dir.y, 0.35f); // behind you reads as below, not above
            markers.push_back({&tag, unit(dir), dist});
        }
    }
    place_tags(canvas, shown);
    for (auto it = shown.rbegin(); it != shown.rend(); ++it)
    {
        if (!avoid || !it->box.overlaps(*avoid))
        {
            draw_tag(canvas, icons, *it);
        }
    }
    for (const auto& m : markers)
    {
        draw_marker(canvas, *m.tag, m.dir, m.dist, safe);
    }
}

} // namespace gsscoop::game
