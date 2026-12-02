#include "StatusBar.h"

#include "HudCanvas.h"
#include "HudIcons.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

namespace gsscoop::game
{
namespace
{

constexpr float k_top = 16.f;
constexpr float k_height = 40.f;
constexpr float k_gap = 10.f;
constexpr float k_cell = 17.f;  // one room code character
constexpr std::size_t k_max_code = 12;
constexpr double k_sweep_seconds = 1.4;

struct Piece
{
    std::string text;
    float px;
    Color color;
    float gap;  // space before it
    bool divider;  // a divider sits in the middle of the gap
};

std::vector<Piece> body_pieces(const core::UiState::StatusView& view)
{
    std::vector<Piece> pieces{{view.primary, 18.f, k_text, 0.f, false}};
    if (!view.secondary.empty())
    {
        pieces.push_back({view.secondary, 16.f, k_text_2, 2 * k_gap + 1, true});
    }
    if (!view.tertiary.empty())
    {
        pieces.push_back({view.tertiary, 14.f, k_text_3, 2 * k_gap + 1, true});
    }
    if (view.progress)
    {
        const int percent = static_cast<int>(std::floor(std::clamp(*view.progress, 0.f, 1.f) * 100.f));
        pieces.push_back({std::format("{}%", percent), 16.f, k_text, k_gap, false});
    }
    return pieces;
}

void draw_progress(HudCanvas& canvas, const core::UiState::StatusView& view, float x, float w, double now)
{
    const float y = k_top + k_height - 3;
    if (view.progress)
    {
        canvas.rect(x, y, w, 3, k_track);
        canvas.rect(x, y, w * std::clamp(*view.progress, 0.f, 1.f), 3, k_orange);
        return;
    }
    if (!view.busy)
    {
        return;
    }
    canvas.rect(x, y, w, 3, k_track);
    const auto t = static_cast<float>(std::fmod(now, k_sweep_seconds) / k_sweep_seconds);
    const float phase = t * t * (3 - 2 * t);
    const float seg_w = 0.3f * w;
    const float seg_x = -seg_w + (w + seg_w) * phase;
    const float from = std::max(0.f, seg_x), to = std::min(w, seg_x + seg_w);
    canvas.rect(x + from, y, to - from, 3, k_orange);
}

float room_width(HudCanvas& canvas, const std::string& code)
{
    return 14 + canvas.measure("ROOM", 12).w + k_gap + static_cast<float>(code.size()) * k_cell + 14;
}

void draw_room(HudCanvas& canvas, const std::string& code, float x, float w)
{
    canvas.rect(x, k_top, w, k_height, k_panel_code);
    canvas.rect(x, k_top + k_height - 2, w, 2, k_orange);
    canvas.text_in_row("ROOM", x + 14, k_top, k_height, k_text_3, 12);
    float cell_x = x + 14 + canvas.measure("ROOM", 12).w + k_gap;
    for (const char c : code)
    {
        const std::string ch(1, c);
        canvas.text_in_row(ch, cell_x + (k_cell - canvas.measure(ch, 22).w) / 2, k_top, k_height, k_orange, 22);
        cell_x += k_cell;
    }
}

} // namespace

float draw_status_bar(HudCanvas& canvas, const HudIcons& icons, const core::UiState::StatusView& view, float screen_w,
                      double now)
{
    if (view.mode == core::UiState::Mode::Off || view.primary.empty())
    {
        return k_top;
    }
    auto* icon = icons.players(canvas.ui());
    const float badge_w = icon ? k_height : 10 + canvas.measure("Co-op", 12).w + 10;

    const auto pieces = body_pieces(view);
    float content = 0;
    for (const auto& piece : pieces)
    {
        content += piece.gap + canvas.measure(piece.text, piece.px).w;
    }
    const float body_w = 14 + content + 16;
    const std::string code = view.room_code.substr(0, k_max_code);
    const float room_w = code.empty() ? 0.f : room_width(canvas, code);
    const float x = std::round((screen_w - badge_w - body_w - room_w) / 2);

    const bool ended = view.mode == core::UiState::Mode::Ended;
    canvas.rect(x, k_top, badge_w, k_height, ended ? k_error : k_orange);
    if (icon)
    {
        canvas.texture(icon, x + 9, k_top + 9, 22, k_ink);
    }
    else
    {
        canvas.text_in_row("Co-op", x + 10, k_top, k_height, k_ink, 12);
    }

    const float body_x = x + badge_w;
    canvas.rect(body_x, k_top, body_w, k_height, k_panel);
    float cursor = body_x + 14;
    for (const auto& piece : pieces)
    {
        if (piece.divider)
        {
            canvas.rect(cursor + k_gap, k_top + 12, 1, 16, k_divider);
        }
        cursor += piece.gap;
        canvas.text_in_row(piece.text, cursor, k_top, k_height, piece.color, piece.px);
        cursor += canvas.measure(piece.text, piece.px).w;
    }
    draw_progress(canvas, view, body_x, body_w, now);
    if (!code.empty())
    {
        draw_room(canvas, code, body_x + body_w, room_w);
    }
    return k_top + k_height + 10;
}

} // namespace gsscoop::game
