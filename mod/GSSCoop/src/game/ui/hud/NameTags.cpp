#include "NameTags.h"

#include "HudCanvas.h"
#include "HudIcons.h"
#include "ScreenEdge.h"

#include <algorithm>
#include <map>
#include <span>
#include <string>

namespace gsscoop::game
{
namespace
{

using core::Vec3;

constexpr float k_marker_alpha = 0.9f;
constexpr float k_activity_range = 20.f; // metres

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

// Nearest first, each pushed up clear of the ones before it, then off the game's HUD.
void place_tags(HudCanvas& canvas, std::vector<Tag>& tags, std::span<const Rect> hud, Point screen)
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
        t.box = clear_of_hud(t.box, hud, screen);
    }
}

// A chip on the edge of the safe area, where a ray from its centre along dir leaves it.
void draw_marker(HudCanvas& canvas, const NameTag& tag, Point dir, float dist, const Rect& safe,
                 std::span<const Rect> hud)
{
    const std::string range = dist >= 0 ? distance_text(dist) : std::string{};
    const float name_w = canvas.measure(tag.name, 14).w;
    const float w = 12 + name_w + (range.empty() ? 0 : 6 + canvas.measure(range, 13).w) + 10, h = 26;
    const EdgeChip at = edge_chip(dir, w, h, safe, hud);
    const Rect& chip = at.chip;

    const Color own = faded(player_color(tag.id), k_marker_alpha);
    canvas.rect(chip, faded(k_panel_tag, k_marker_alpha));
    canvas.rect(chip.x, chip.y, 2, h, own);
    canvas.text_in_row(tag.name, chip.x + 12, chip.y, h, faded(k_text, k_marker_alpha), 14);
    if (!range.empty())
    {
        canvas.text_in_row(range, chip.x + 12 + name_w + 6, chip.y, h, faded(k_text_3, k_marker_alpha), 13);
    }
    draw_chevron(canvas, at, own);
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
    const auto view = view_axes(canvas, screen);
    const Rect safe = hud_safe_area(screen);
    const auto hud = core::game_hud_rects(screen);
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
        const float dist = distance_m(view, head);
        const auto p = canvas.project(head);
        if (p && inside(safe, *p))
        {
            Tag shown_tag{&tag, *p, dist, ping_of(players, tag.id)};
            shown_tag.scale = tag_scale(tag.id, std::max(dist, 0.f));
            shown.push_back(std::move(shown_tag));
        }
        else if (const auto dir = edge_direction(p, view, head, screen))
        {
            markers.push_back({&tag, *dir, dist});
        }
    }
    place_tags(canvas, shown, hud, screen);
    for (auto it = shown.rbegin(); it != shown.rend(); ++it)
    {
        if (!avoid || !it->box.overlaps(*avoid))
        {
            draw_tag(canvas, icons, *it);
        }
    }
    for (const auto& m : markers)
    {
        draw_marker(canvas, *m.tag, m.dir, m.dist, safe, hud);
    }
}

} // namespace gsscoop::game
