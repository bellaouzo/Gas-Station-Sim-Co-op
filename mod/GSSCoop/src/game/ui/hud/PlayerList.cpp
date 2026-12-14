#include "PlayerList.h"

#include "core/Version.h"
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

constexpr float k_top = 240.f;
constexpr float k_width = 420.f;
constexpr float k_header_h = 44.f;
constexpr float k_row_h = 40.f;
constexpr float k_footer_h = 28.f;
constexpr float k_right = 404.f; // right edge of the right-aligned column, from the left edge
constexpr float k_footer_gap = 12.f;
constexpr double k_show_seconds = 0.12;
constexpr double k_hide_seconds = 0.08;

bool alone(const OverlayFrame& frame)
{
    return frame.status.mode == core::UiState::Mode::Hosting && frame.players.size() <= 1;
}

std::vector<core::PlayerView> host_first(std::vector<core::PlayerView> players)
{
    std::sort(players.begin(), players.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    return players; // the host is player 1
}

} // namespace

void PlayerList::tick(bool held, double dt)
{
    const double step = held ? dt / k_show_seconds : -dt / k_hide_seconds;
    m_alpha = std::clamp(m_alpha + static_cast<float>(step), 0.f, 1.f);
}

std::optional<Rect> PlayerList::rect(const OverlayFrame& frame, float screen_w) const
{
    if (m_alpha <= 0.f || frame.players.empty())
    {
        return std::nullopt;
    }
    const auto rows = static_cast<float>(frame.players.size() + (alone(frame) ? 1 : 0));
    const float y = k_top + 6 * (1 - ease_out_cubic(m_alpha));
    return Rect{std::round((screen_w - k_width) / 2), y, k_width, k_header_h + rows * k_row_h + k_footer_h};
}

void PlayerList::draw(HudCanvas& canvas, const HudIcons& icons, const OverlayFrame& frame, float screen_w)
{
    const auto box = rect(frame, screen_w);
    if (!box)
    {
        return;
    }
    const auto players = host_first(frame.players);
    draw_header(canvas, icons, *box, static_cast<int>(players.size()));
    float y = box->y + k_header_h;
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        draw_row(canvas, icons, players[i], box->x, y, i + 1 == players.size() && !alone(frame));
        y += k_row_h;
    }
    if (alone(frame))
    {
        canvas.rect(box->x, y, k_width, k_row_h, faded(k_panel, m_alpha));
        const std::string hint = frame.status.room_code.empty()
                                     ? std::string("Waiting for players")
                                     : "Waiting for players. Share room code " + frame.status.room_code;
        canvas.text_in_row(hint, box->x + 42, y, k_row_h, faded(k_text_3, m_alpha), 15);
        y += k_row_h;
    }
    draw_footer(canvas, frame, box->x, y);
}

void PlayerList::draw_header(HudCanvas& canvas, const HudIcons& icons, const Rect& box, int count)
{
    canvas.rect(box.x, box.y, k_width, k_header_h, faded(k_panel_head, m_alpha));
    canvas.rect(box.x, box.y, k_width, 3, faded(k_orange, m_alpha));
    auto* icon = icons.players(canvas.ui());
    if (icon)
    {
        canvas.texture(icon, box.x + 16, box.y + 13, 18, faded(k_orange, m_alpha));
    }
    canvas.text_in_row("Players", box.x + (icon ? 44.f : 16.f), box.y, k_header_h, faded(k_text, m_alpha), 18);
    const std::string total = std::format("{} / {}", count, core::k_max_players);
    canvas.text_in_row(total, box.x + k_right - canvas.measure(total, 16).w, box.y, k_header_h,
                       faded(k_text_3, m_alpha), 16);
}

void PlayerList::draw_row(HudCanvas& canvas, const HudIcons& icons, const core::PlayerView& player, float x, float y,
                          bool last)
{
    const float a = m_alpha;
    const bool host = player.id == core::k_host_player;
    canvas.rect(x, y, k_width, k_row_h, faded(k_panel, a));
    if (player.is_local)
    {
        canvas.rect(x, y, k_width, k_row_h, faded(k_local_wash, a));
    }
    canvas.rect(x, y, 3, k_row_h, faded(player_color(player.id), a));
    if (host)
    {
        canvas.texture(icons.host(canvas.ui()), x + 13, y + 12, 16, faded(k_orange, a));
    }
    canvas.text_in_row(player.name, x + 39, y, k_row_h, faded(k_text, a), 17);

    float chip_x = x + 39 + canvas.measure(player.name, 17).w + 10;
    const auto chip = [&](const char* label, Color bg, Color fg) {
        const float w = 6 + canvas.measure(label, 11).w + 6;
        canvas.rect(chip_x, y + 11, w, 18, faded(bg, a));
        canvas.text_in_row(label, chip_x + 6, y + 11, 18, faded(fg, a), 11);
        chip_x += w + 6;
    };
    if (host)
    {
        chip("HOST", k_host_chip, k_orange);
    }
    if (player.is_local)
    {
        chip("YOU", k_you_chip, k_you_label);
    }

    if (!player.is_local)
    {
        const auto quality = player.ping_ms ? ping_quality(*player.ping_ms) : PingQuality{0, k_text_off};
        for (int i = 0; i < 4; ++i)
        {
            const float bar_h = 4.f + 3.f * static_cast<float>(i);
            const Color c = i < quality.bars ? quality.color : k_unlit;
            canvas.rect(x + 320 + 5.f * static_cast<float>(i), y + 27 - bar_h, 3, bar_h, faded(c, a));
        }
        const std::string ping = player.ping_ms ? std::format("{} ms", *player.ping_ms) : std::string("...");
        canvas.text_in_row(ping, x + k_right - canvas.measure(ping, 15).w, y, k_row_h, faded(quality.color, a), 15);
    }
    if (!last)
    {
        canvas.rect(x, y + k_row_h - 1, k_width, 1, faded(k_row_line, a));
    }
}

void PlayerList::draw_footer(HudCanvas& canvas, const OverlayFrame& frame, float x, float y)
{
    canvas.rect(x, y, k_width, k_footer_h, faded(k_panel_head, m_alpha));
    float left = x + 16;
    float right = x + k_right;
    if (!frame.status.tertiary.empty() && frame.status.mode != core::UiState::Mode::Joining)
    {
        canvas.text_in_row(frame.status.tertiary, left, y, k_footer_h, faded(k_text_4, m_alpha), 12);
        left += canvas.measure(frame.status.tertiary, 12).w;
    }
    if (!frame.status.room_code.empty())
    {
        const std::string room = "Room " + frame.status.room_code;
        right -= canvas.measure(room, 12).w;
        canvas.text_in_row(room, right, y, k_footer_h, faded(k_text_3, m_alpha), 12);
    }
    if (!frame.version.empty())
    {
        const float w = canvas.measure(frame.version, 12).w;
        const float at = std::round(x + (k_width - w) / 2);
        if (at >= left + k_footer_gap && at + w <= right - k_footer_gap)
        {
            canvas.text_in_row(frame.version, at, y, k_footer_h, faded(k_text_off, m_alpha), 12);
        }
    }
}

} // namespace gsscoop::game
