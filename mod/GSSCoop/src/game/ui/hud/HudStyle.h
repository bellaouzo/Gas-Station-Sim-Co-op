#pragma once
// Colours and sizes of the co-op HUD. Sizes are pixels at 1080p; HudCanvas scales them.
#include "core/Types.h"
#include "core/UiState.h"

#include <algorithm>
#include <cstdint>
#include <optional>

namespace gsscoop::game
{

// sRGB 0..1, as picked; HudCanvas converts to what the canvas wants
struct Color
{
    float r, g, b, a;
};

constexpr Color hex(std::uint32_t rgba)
{
    return {static_cast<float>((rgba >> 24) & 0xFF) / 255.f, static_cast<float>((rgba >> 16) & 0xFF) / 255.f,
            static_cast<float>((rgba >> 8) & 0xFF) / 255.f, static_cast<float>(rgba & 0xFF) / 255.f};
}

constexpr Color faded(Color c, float alpha)
{
    return {c.r, c.g, c.b, c.a * std::clamp(alpha, 0.f, 1.f)};
}

inline constexpr Color k_orange = hex(0xF88F14FF);
inline constexpr Color k_panel = hex(0x141417D6);
inline constexpr Color k_panel_tag = hex(0x141417B8);
inline constexpr Color k_panel_head = hex(0x0E0E10EB);
inline constexpr Color k_panel_code = hex(0x1E1E23E6);
inline constexpr Color k_text = hex(0xF4F4F5FF);
inline constexpr Color k_text_2 = hex(0xC4C4CCFF);
inline constexpr Color k_text_3 = hex(0xA1A1AAFF);
inline constexpr Color k_text_4 = hex(0x8B8B94FF);
inline constexpr Color k_text_off = hex(0x71717AFF);
inline constexpr Color k_divider = hex(0xFFFFFF2E);
inline constexpr Color k_row_line = hex(0xFFFFFF12);
inline constexpr Color k_local_wash = hex(0xFFFFFF0A);
inline constexpr Color k_track = hex(0xFFFFFF1F);
inline constexpr Color k_unlit = hex(0xFFFFFF2E);
inline constexpr Color k_unlit_tag = hex(0xFFFFFF33);
inline constexpr Color k_good = hex(0x4ADE80FF);
inline constexpr Color k_fair = hex(0xFACC15FF);
inline constexpr Color k_poor = hex(0xFB923CFF);
inline constexpr Color k_bad = hex(0xF87171FF);
inline constexpr Color k_error = hex(0xEF4444FF);
inline constexpr Color k_leave = hex(0xA1A1AAFF);
inline constexpr Color k_ink = hex(0x141417FF);
inline constexpr Color k_host_chip = hex(0xF88F1433);
inline constexpr Color k_you_chip = hex(0xFFFFFF1F);
inline constexpr Color k_you_label = hex(0xE4E4E7FF);

// The accent bar of a toast, and of the main menu's status line.
constexpr Color toast_color(core::ToastKind kind)
{
    switch (kind)
    {
    case core::ToastKind::Join:
        return k_good;
    case core::ToastKind::Leave:
        return k_leave;
    case core::ToastKind::Warning:
        return k_fair;
    case core::ToastKind::Error:
        return k_error;
    default:
        return k_orange;
    }
}

// The colour the player chose, or the one the host gave them (StyleShare); until the host says, one by id.
// Game thread only.
Color player_color(core::PlayerId id);
// nullopt goes back to the colour by id.
void set_player_color(core::PlayerId id, std::optional<std::uint32_t> rgb);
void clear_player_colors();

struct PingQuality
{
    int bars;
    Color color;
};

constexpr PingQuality ping_quality(int ms)
{
    if (ms < 80)
    {
        return {4, k_good};
    }
    if (ms < 150)
    {
        return {3, k_fair};
    }
    if (ms < 250)
    {
        return {2, k_poor};
    }
    return {1, k_bad};
}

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

inline float ease_out_cubic(float t)
{
    const float u = 1.f - std::clamp(t, 0.f, 1.f);
    return 1.f - u * u * u;
}

} // namespace gsscoop::game
