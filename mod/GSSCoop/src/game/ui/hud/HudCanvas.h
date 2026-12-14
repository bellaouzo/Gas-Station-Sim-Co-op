#pragma once
#include "core/Every.h"
#include "core/TextSizeCache.h"
#include "core/Types.h"
#include "game/engine/FunctionCall.h"
#include "HudStyle.h"

#include <optional>
#include <string_view>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

using core::TextSize;

class TextMetrics
{
  public:
    void begin_frame(float ui, int view_w, int view_h, double now);

  private:
    friend class HudCanvas;

    float m_em{};        // the font's pixel size at Scale 1, measured again with the sizes
    float m_logged_em{}; // the last one logged
    core::Every m_slow_log{10.0};
    core::Every m_change_log{10.0};
    core::TextSizeCache m_sizes;
};

// Draw calls on the HUD canvas, which only exists while ReceiveDrawHUD runs. Positions and sizes are in
// 1080p pixels and get scaled by ui; text sizes are pixel heights, and text is UTF-8.
class HudCanvas
{
  public:
    struct Ray
    {
        core::Vec3 origin, dir;
    };

    HudCanvas(RC::Unreal::UObject* hud, RC::Unreal::UObject* font, float ui, TextMetrics& metrics);

    bool valid() const { return m_text.valid() && m_size.valid() && m_rect.valid() && m_project.valid(); }
    bool failed() const { return m_failed; }
    float ui() const { return m_ui; }

    TextSize measure(std::string_view text, float px);
    void text(std::string_view text, float x, float y, Color color, float px);
    // text whose box is centred vertically on a row from y to y + h
    void text_in_row(std::string_view text, float x, float y, float h, Color color, float px);
    void rect(float x, float y, float w, float h, Color color);
    void rect(const Rect& r, Color color) { rect(r.x, r.y, r.w, r.h, color); }
    void line(Point from, Point to, Color color, float thickness);
    void texture(RC::Unreal::UObject* texture, float x, float y, float size, Color tint);

    // nothing when the point is behind the camera
    std::optional<Point> project(core::Vec3 world);
    std::optional<Ray> deproject(Point screen);

  private:
    float em();
    void track(bool ok) { m_failed = m_failed || !ok; }
    // Runs a text call and logs one that stalls the frame, with the text and size that did it.
    void invoke_text(FunctionCall& call, const char* what, std::string_view text, float size, bool ready);

    FunctionCall m_text;
    FunctionCall m_size;
    FunctionCall m_rect;
    FunctionCall m_project;
    FunctionCall m_line;
    FunctionCall m_texture;
    FunctionCall m_deproject;
    RC::Unreal::UObject* m_font;
    float m_ui;
    TextMetrics& m_metrics;
    bool m_failed{};
};

} // namespace gsscoop::game
