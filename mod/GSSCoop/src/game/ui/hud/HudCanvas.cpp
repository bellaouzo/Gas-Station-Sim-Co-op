#include "HudCanvas.h"

#include "common/Platform.h"
#include "game/engine/Log.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

constexpr float k_default_em = 13.33f;
constexpr float k_line_em = 1.17f;              // GetTextSize height of one line, in ems
constexpr std::uint8_t k_blend_translucent = 2; // EBlendMode
constexpr double k_slow_text = 0.005;

struct LinearColor
{
    float r, g, b, a;
};
static_assert(sizeof(LinearColor) == 16); // FLinearColor

float srgb_to_linear(float c)
{
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

// Every HUD colour is picked as 8-bit sRGB, so the 256 values are converted once.
float to_linear(float c)
{
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t{};
        for (std::size_t i = 0; i < t.size(); ++i)
        {
            t[i] = srgb_to_linear(static_cast<float>(i) / 255.f);
        }
        return t;
    }();
    const float scaled = c * 255.f;
    const float nearest = std::round(scaled);
    if (nearest < 0.f || nearest > 255.f || std::abs(scaled - nearest) > 1e-3f)
    {
        return srgb_to_linear(c);
    }
    return table[static_cast<std::size_t>(nearest)];
}

// The canvas applies display gamma, so it wants linear colour.
LinearColor canvas_color(Color c)
{
    return {to_linear(c.r), to_linear(c.g), to_linear(c.b), c.a};
}

float px(float v, float ui)
{
    return std::round(v * ui);
}

// Text sizes snap to whole screen pixels. Each new size makes the engine rasterize the font's glyphs
// again, and name tags scale with distance, so unsnapped they asked for a new size nearly every frame.
float snap_text(float size, float ui)
{
    return std::max(1.f, px(size, ui)) / ui;
}

} // namespace

void TextMetrics::begin_frame(float ui, int view_w, int view_h, double now)
{
    if (m_sizes.begin_frame(ui, view_w, view_h, now))
    {
        m_em = 0.f;
    }
}

HudCalls::Set::Set(UObject* hud)
    : text(hud, STR("DrawText")), size(hud, STR("GetTextSize")), rect(hud, STR("DrawRect")),
      project(hud, STR("Project")), line(hud, STR("DrawLine")), texture(hud, STR("DrawTexture")),
      deproject(hud, STR("Deproject"))
{
}

HudCalls::Set& HudCalls::bind(UObject* hud)
{
    if (!m_set || m_hud.Get() != hud)
    {
        m_set.emplace(hud);
        m_hud = RC::Unreal::FWeakObjectPtr(hud);
    }
    return *m_set;
}

HudCanvas::HudCanvas(HudCalls::Set& calls, UObject* font, float ui, TextMetrics& metrics)
    : m_text(calls.text), m_size(calls.size), m_rect(calls.rect), m_project(calls.project), m_line(calls.line),
      m_texture(calls.texture), m_deproject(calls.deproject), m_wide(calls.wide), m_font(font), m_ui(ui),
      m_metrics(metrics)
{
}

// Most HUD text is ASCII, which needs no conversion call.
const std::wstring& HudCanvas::wide(std::string_view text)
{
    const bool ascii =
        std::all_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
    if (ascii)
    {
        m_wide.assign(text.begin(), text.end());
    }
    else
    {
        m_wide = platform::utf8_to_wide(text);
    }
    return m_wide;
}

float HudCanvas::em()
{
    if (m_metrics.m_em > 0.f)
    {
        return m_metrics.m_em;
    }
    track(m_size.set_string("Text", L"Hg") && m_size.set<UObject*>("Font", m_font) && m_size.set<float>("Scale", 1.f) &&
          m_size.invoke());
    const float h = m_size.get<float>("OutHeight").value_or(0.f);
    const float measured = h / k_line_em;
    m_metrics.m_em = measured > 5.f && measured < 40.f ? measured : k_default_em;
    if (std::abs(m_metrics.m_em - m_metrics.m_logged_em) > 0.01f)
    {
        m_metrics.m_logged_em = m_metrics.m_em;
        log_info("ui", std::format("HUD font: {:.2f} px at scale 1", m_metrics.m_em));
    }
    return m_metrics.m_em;
}

TextSize HudCanvas::measure(std::string_view text, float size)
{
    size = snap_text(size, m_ui);
    if (const auto cached = m_metrics.m_sizes.find(text, size))
    {
        return *cached;
    }
    invoke_text(m_size, "measuring", text, size,
                m_size.set_string("Text", wide(text)) && m_size.set<UObject*>("Font", m_font) &&
                    m_size.set<float>("Scale", size / em() * m_ui));
    const TextSize result{m_size.get<float>("OutWidth").value_or(0.f) / m_ui,
                          m_size.get<float>("OutHeight").value_or(0.f) / m_ui};
    const auto before = m_metrics.m_sizes.store(text, size, result);
    const double now = platform::now_seconds();
    if (before && m_metrics.m_change_log.due(now))
    {
        log_info("ui", std::format("HUD: '{}' at {:.0f} px measured {:.0f}x{:.0f}, was {:.0f}x{:.0f}", text,
                                   size * m_ui, result.w * m_ui, result.h * m_ui, before->w * m_ui, before->h * m_ui));
    }
    return result;
}

void HudCanvas::text(std::string_view text, float x, float y, Color color, float size)
{
    if (color.a <= 0.f)
    {
        return;
    }
    size = snap_text(size, m_ui);
    invoke_text(m_text, "drawing", text, size,
                m_text.set_string("Text", wide(text)) && m_text.set<LinearColor>("TextColor", canvas_color(color)) &&
                    m_text.set<float>("ScreenX", px(x, m_ui)) && m_text.set<float>("ScreenY", px(y, m_ui)) &&
                    m_text.set<UObject*>("Font", m_font) && m_text.set<float>("Scale", size / em() * m_ui) &&
                    m_text.set<bool>("bScalePosition", false));
}

void HudCanvas::invoke_text(FunctionCall& call, const char* what, std::string_view text, float size, bool ready)
{
    const double start = platform::now_seconds();
    track(ready && call.invoke());
    const double took = platform::now_seconds() - start;
    if (took >= k_slow_text && m_metrics.m_slow_log.due(start))
    {
        log_info("perf", std::format("HUD: {} '{}' at {:.0f} px took {:.1f} ms", what, text, size * m_ui, took * 1000));
    }
}

void HudCanvas::text_in_row(std::string_view line, float x, float y, float h, Color color, float size)
{
    text(line, x, y + (h - measure(line, size).h) / 2, color, size);
}

void HudCanvas::rect(float x, float y, float w, float h, Color color)
{
    if (color.a <= 0.f || w <= 0.f || h <= 0.f)
    {
        return;
    }
    // Round both edges so rects that touch at 1080p still touch when scaled.
    const float x0 = px(x, m_ui), y0 = px(y, m_ui);
    const float sw = std::max(1.f, px(x + w, m_ui) - x0), sh = std::max(1.f, px(y + h, m_ui) - y0);
    track(m_rect.set<LinearColor>("RectColor", canvas_color(color)) && m_rect.set<float>("ScreenX", x0) &&
          m_rect.set<float>("ScreenY", y0) && m_rect.set<float>("ScreenW", sw) && m_rect.set<float>("ScreenH", sh) &&
          m_rect.invoke());
}

void HudCanvas::line(Point from, Point to, Color color, float thickness)
{
    if (!m_line.valid() || color.a <= 0.f)
    {
        return;
    }
    track(m_line.set<float>("StartScreenX", from.x * m_ui) && m_line.set<float>("StartScreenY", from.y * m_ui) &&
          m_line.set<float>("EndScreenX", to.x * m_ui) && m_line.set<float>("EndScreenY", to.y * m_ui) &&
          m_line.set<LinearColor>("LineColor", canvas_color(color)) &&
          m_line.set<float>("LineThickness", thickness * m_ui) && m_line.invoke());
}

void HudCanvas::texture(UObject* texture, float x, float y, float size, Color tint)
{
    if (!m_texture.valid() || !texture || tint.a <= 0.f)
    {
        return;
    }
    const float s = px(size, m_ui);
    track(m_texture.set<UObject*>("Texture", texture) && m_texture.set<float>("ScreenX", px(x, m_ui)) &&
          m_texture.set<float>("ScreenY", px(y, m_ui)) && m_texture.set<float>("ScreenW", s) &&
          m_texture.set<float>("ScreenH", s) && m_texture.set<float>("TextureUWidth", 1.f) &&
          m_texture.set<float>("TextureVHeight", 1.f) && m_texture.set<LinearColor>("TintColor", canvas_color(tint)) &&
          m_texture.set<std::uint8_t>("BlendMode", k_blend_translucent) && m_texture.set<float>("Scale", 1.f) &&
          m_texture.invoke());
}

std::optional<Point> HudCanvas::project(core::Vec3 world)
{
    const bool ok = m_project.set<core::Vec3>("Location", world) && m_project.invoke();
    track(ok);
    const auto screen = ok ? m_project.get<core::Vec3>("ReturnValue") : std::nullopt;
    if (!screen || screen->z <= 0.f) // Project returns Z = 0 for points behind the camera
    {
        return std::nullopt;
    }
    return Point{screen->x / m_ui, screen->y / m_ui};
}

std::optional<HudCanvas::Ray> HudCanvas::deproject(Point screen)
{
    if (!m_deproject.valid() || !m_deproject.set<float>("ScreenX", screen.x * m_ui) ||
        !m_deproject.set<float>("ScreenY", screen.y * m_ui) || !m_deproject.invoke())
    {
        return std::nullopt;
    }
    const auto origin = m_deproject.get<core::Vec3>("WorldPosition");
    const auto dir = m_deproject.get<core::Vec3>("WorldDirection");
    if (!origin || !dir)
    {
        return std::nullopt;
    }
    return Ray{*origin, *dir};
}

} // namespace gsscoop::game
