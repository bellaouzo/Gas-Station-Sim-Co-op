#include "Overlay.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "common/Platform.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <utility>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

// The game's HUD Blueprint implements the event. The /Script/Engine.HUD declaration has no body, so the
// registry can't hook it.
constexpr const char* k_draw_hook = "/Game/NewUI/GSS_NewHUD_BP.GSS_NewHUD_BP_C:ReceiveDrawHUD";
// F1 and photo mode both hide the game's HUD widgets through this; the overlay follows it.
constexpr const char* k_hud_toggle_hook = "/Script/GSS2.GSS_NewHud:ToggleHudWidgets";
constexpr std::uint8_t k_collapsed = 1;  // ESlateVisibility
constexpr std::uint8_t k_hidden = 2;
constexpr const RC::CharType* k_font_path = STR("/Engine/EngineFonts/Roboto.Roboto");
constexpr int k_list_key = 0xA4;  // VK_LMENU
constexpr double k_no_draw_warning = 15.0;

constexpr float k_margin = 16.f;
constexpr float k_pad = 6.f;
constexpr float k_gap = 4.f;
constexpr float k_status_scale = 1.f;
constexpr float k_list_scale = 1.2f;
constexpr float k_tag_scale = 1.f;
constexpr float k_list_top = 0.25f;  // share of the screen height
constexpr float k_column_gap = 32.f;

struct Color
{
    float r, g, b, a;
};
static_assert(sizeof(Color) == 16);  // FLinearColor

constexpr Color k_backdrop{0.f, 0.f, 0.f, 0.55f};
constexpr Color k_text{1.f, 1.f, 1.f, 1.f};
constexpr Color k_toast{1.f, 0.88f, 0.5f, 1.f};
constexpr Color k_dim{0.75f, 0.75f, 0.75f, 1.f};

struct TextSize
{
    float w{}, h{};
};

// The canvas behind these calls only exists while ReceiveDrawHUD runs.
class HudCanvas
{
  public:
    HudCanvas(UObject* hud, UObject* font)
        : m_text(hud, STR("DrawText")), m_size(hud, STR("GetTextSize")), m_rect(hud, STR("DrawRect")),
          m_project(hud, STR("Project")), m_font(font)
    {
    }

    bool valid() const { return m_text.valid() && m_size.valid() && m_rect.valid() && m_project.valid(); }
    bool failed() const { return m_failed; }

    TextSize measure(const std::wstring& text, float scale)
    {
        track(m_size.set_string("Text", text) && m_size.set<UObject*>("Font", m_font) &&
              m_size.set<float>("Scale", scale) && m_size.invoke());
        return {m_size.get<float>("OutWidth").value_or(0.f), m_size.get<float>("OutHeight").value_or(0.f)};
    }

    void text(const std::wstring& text, float x, float y, Color color, float scale)
    {
        track(m_text.set_string("Text", text) && m_text.set<Color>("TextColor", color) &&
              m_text.set<float>("ScreenX", x) && m_text.set<float>("ScreenY", y) &&
              m_text.set<UObject*>("Font", m_font) && m_text.set<float>("Scale", scale) &&
              m_text.set<bool>("bScalePosition", false) && m_text.invoke());
    }

    void rect(float x, float y, float w, float h, Color color)
    {
        track(m_rect.set<Color>("RectColor", color) && m_rect.set<float>("ScreenX", x) &&
              m_rect.set<float>("ScreenY", y) && m_rect.set<float>("ScreenW", w) &&
              m_rect.set<float>("ScreenH", h) && m_rect.invoke());
    }

    // Screen pixels, or nothing when the point is behind the camera (Project returns Z = 0 then).
    std::optional<core::Vec3> project(core::Vec3 world)
    {
        const bool ok = m_project.set<core::Vec3>("Location", world) && m_project.invoke();
        track(ok);
        const auto screen = ok ? m_project.get<core::Vec3>("ReturnValue") : std::nullopt;
        if (!screen || screen->z <= 0.f)
        {
            return std::nullopt;
        }
        return screen;
    }

    // Text on a translucent box, top-left at (x, y). Returns the box height.
    float boxed(const std::wstring& line, float x, float y, Color color, float scale)
    {
        const TextSize size = measure(line, scale);
        rect(x, y, size.w + 2 * k_pad, size.h + 2 * k_pad, k_backdrop);
        text(line, x + k_pad, y + k_pad, color, scale);
        return size.h + 2 * k_pad;
    }

  private:
    void track(bool ok) { m_failed = m_failed || !ok; }

    FunctionCall m_text;
    FunctionCall m_size;
    FunctionCall m_rect;
    FunctionCall m_project;
    UObject* m_font;
    bool m_failed{};
};

// Top centre: the game's own widgets fill the corners (money and needs top left, clock top right),
// and they draw over the HUD canvas.
void draw_status(HudCanvas& canvas, const OverlayFrame& frame, float screen_w, float ui)
{
    const float scale = k_status_scale * ui;
    float y = k_margin * ui;
    const auto line = [&](const std::string& utf8, Color color) {
        const std::wstring text = platform::utf8_to_wide(utf8);
        const float w = canvas.measure(text, scale).w + 2 * k_pad;
        y += canvas.boxed(text, (screen_w - w) / 2, y, color, scale) + k_gap * ui;
    };
    if (!frame.status_line.empty())
    {
        line(frame.status_line, k_text);
    }
    for (const auto& toast : frame.toasts)
    {
        line(toast, k_toast);
    }
}

std::wstring player_label(const core::PlayerView& player)
{
    std::wstring label = platform::utf8_to_wide(player.name);
    const bool host = player.id == core::k_host_player;
    if (host || player.is_local)
    {
        label += host && player.is_local ? L"  (host, you)" : host ? L"  (host)" : L"  (you)";
    }
    return label;
}

void draw_players(HudCanvas& canvas, const std::vector<core::PlayerView>& players, float screen_w, float screen_h,
                  float ui)
{
    const float scale = k_list_scale * ui;
    struct Row
    {
        std::wstring label, ping;
        TextSize label_size, ping_size;
    };
    std::vector<Row> rows;
    const std::wstring title = std::format(L"Players ({})", players.size());
    const TextSize title_size = canvas.measure(title, scale);
    float label_w = title_size.w;
    float ping_w = 0.f;
    for (const auto& player : players)
    {
        Row row{player_label(player), player.ping_ms ? std::format(L"{} ms", *player.ping_ms) : L"-"};
        row.label_size = canvas.measure(row.label, scale);
        row.ping_size = canvas.measure(row.ping, scale);
        label_w = std::max(label_w, row.label_size.w);
        ping_w = std::max(ping_w, row.ping_size.w);
        rows.push_back(std::move(row));
    }
    const float line_h = title_size.h + k_gap * ui;
    const float pad = 2 * k_pad * ui;
    const float w = label_w + k_column_gap * ui + ping_w + 2 * pad;
    const float h = line_h * static_cast<float>(rows.size() + 1) + 2 * pad;
    const float x = (screen_w - w) / 2;
    float y = screen_h * k_list_top;
    canvas.rect(x, y, w, h, k_backdrop);
    y += pad;
    canvas.text(title, x + pad, y, k_dim, scale);
    for (const auto& row : rows)
    {
        y += line_h;
        canvas.text(row.label, x + pad, y, k_text, scale);
        canvas.text(row.ping, x + w - pad - row.ping_size.w, y, k_dim, scale);
    }
}

void draw_tags(HudCanvas& canvas, const std::vector<NameTag>& tags, float screen_w, float screen_h, float ui)
{
    const float scale = k_tag_scale * ui;
    for (const auto& tag : tags)
    {
        const auto screen = canvas.project({tag.x, tag.y, tag.z});
        if (!screen || screen->x < 0.f || screen->y < 0.f || screen->x > screen_w || screen->y > screen_h)
        {
            continue;
        }
        const std::wstring name = platform::utf8_to_wide(tag.name);
        const TextSize size = canvas.measure(name, scale);
        const float pad = k_pad * ui * 0.5f;
        const float x = screen->x - size.w / 2;
        const float y = screen->y - size.h;
        canvas.rect(x - pad, y - pad, size.w + 2 * pad, size.h + 2 * pad, k_backdrop);
        canvas.text(name, x, y, k_text, scale);
    }
}

} // namespace

void Overlay::install(HookRegistry& hooks)
{
    m_installed = hooks.post(k_draw_hook, "ui", [this](HookCall& call) { draw(call); }).has_value();
    if (!m_installed)
    {
        log_error("ui", "can't declare the HUD draw hook; the co-op overlay is off");
    }
    hooks.post(k_hud_toggle_hook, "ui", [this](HookCall& call) {
        const auto visibility = call.get<std::uint8_t>("Visibility");
        const bool hide = visibility && (*visibility == k_collapsed || *visibility == k_hidden);
        m_hidden_by = hide ? RC::Unreal::FWeakObjectPtr(call.self()) : RC::Unreal::FWeakObjectPtr();
    });
}

void Overlay::set_frame(OverlayFrame frame)
{
    m_frame = std::move(frame);
    check_draw_seen(platform::now_seconds());
}

bool Overlay::list_key_held() const
{
    return platform::key_held(k_list_key) && platform::own_window_has_focus();
}

void Overlay::set_enabled(bool show_overlay, bool show_name_tags)
{
    m_show = show_overlay;
    m_show_tags = show_name_tags;
}

void Overlay::check_draw_seen(double now)
{
    const bool wants_draw = m_show && (!m_frame.status_line.empty() || !m_frame.name_tags.empty());
    if (m_drew || m_no_draw_logged || !m_installed || !wants_draw)
    {
        m_waiting_since = -1.0;
        return;
    }
    if (m_waiting_since < 0.0)
    {
        m_waiting_since = now;
    }
    else if (now - m_waiting_since > k_no_draw_warning)
    {
        m_no_draw_logged = true;
        log_warn("ui", std::format("'{}' hasn't run in {:.0f} s, so no co-op text is on screen. Either the hook "
                                   "never resolved or the HUD is hidden",
                                   k_draw_hook, k_no_draw_warning));
    }
}

UObject* Overlay::font()
{
    if (UObject* font = m_font.Get())
    {
        return font;
    }
    if (!std::exchange(m_font_searched, true))
    {
        UObject* font = RC::Unreal::UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, k_font_path);
        if (font)
        {
            m_font = RC::Unreal::FWeakObjectPtr(font);
            return font;
        }
        log_warn("ui", "Roboto font not found; HUD text uses the engine's default font");
    }
    return nullptr;  // DrawText and GetTextSize fall back to the engine's medium font
}

void Overlay::draw(HookCall& call)
{
    if (!m_show || m_broken || (call.self() && m_hidden_by.Get() == call.self()))
    {
        return;
    }
    const auto size_x = call.get<std::int32_t>("SizeX");
    const auto size_y = call.get<std::int32_t>("SizeY");
    if (!call.self() || !size_x || !size_y || *size_x <= 0 || *size_y <= 0)
    {
        return;
    }
    UObject* hud_font = font();
    if (!std::exchange(m_drew, true))
    {
        log_info("ui", std::format("first HUD draw: {}x{}, {} font", *size_x, *size_y, hud_font ? "Roboto" : "default"));
    }
    HudCanvas canvas(call.self(), hud_font);
    if (!canvas.valid())
    {
        m_broken = true;
        log_error("ui", "the HUD has no DrawText, GetTextSize, DrawRect or Project; the co-op overlay is off");
        return;
    }
    const auto w = static_cast<float>(*size_x);
    const auto h = static_cast<float>(*size_y);
    const float ui = std::max(1.f, h / 1080.f);
    if (m_show_tags)
    {
        draw_tags(canvas, m_frame.name_tags, w, h, ui);
    }
    draw_status(canvas, m_frame, w, ui);
    if (!m_frame.players.empty() && list_key_held())
    {
        draw_players(canvas, m_frame.players, w, h, ui);
    }
    if (canvas.failed())
    {
        m_broken = true;
        log_error("ui", "a HUD draw call didn't take its parameters; the co-op overlay is off");
    }
}

} // namespace gsscoop::game
